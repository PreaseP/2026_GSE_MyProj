#include "stdafx.h"
#include "WorldSociety.h"
#include <limits>
#include <algorithm>
#include <cmath>
#include <utility>

namespace
{
    constexpr int MonsterWeights[][3] = {{60, 25, 15}, {15, 60, 25}, {25, 15, 60}, {45, 15, 40},
                                         {40, 45, 15}, {15, 40, 45}, {34, 33, 33}};
    using Position = WorldSociety::Position;
    // Each preset uses three roads aligned to the world grid. Offsets are relative to the hunting ground.
    constexpr Position MonsterSpawnPresets[][15] = {
        {{-320, -384},
         {-160, -384},
         {0, -384},
         {160, -384},
         {320, -384},
         {-296, 0},
         {-136, 0},
         {24, 0},
         {184, 0},
         {344, 0},
         {-340, 384},
         {-180, 384},
         {-20, 384},
         {140, 384},
         {300, 384}},
        {{-290, -768},
         {-130, -768},
         {30, -768},
         {190, -768},
         {350, -768},
         {-318, -384},
         {-158, -384},
         {2, -384},
         {162, -384},
         {322, -384},
         {-344, 0},
         {-184, 0},
         {-24, 0},
         {136, 0},
         {296, 0}},
        {{-334, 0},
         {-174, 0},
         {-14, 0},
         {146, 0},
         {306, 0},
         {-290, 384},
         {-130, 384},
         {30, 384},
         {190, 384},
         {350, 384},
         {-316, 768},
         {-156, 768},
         {4, 768},
         {164, 768},
         {324, 768}},
        {{-282, -768},
         {-122, -768},
         {38, -768},
         {198, -768},
         {358, -768},
         {-330, 0},
         {-170, 0},
         {-10, 0},
         {150, 0},
         {310, 0},
         {-306, 768},
         {-146, 768},
         {14, 768},
         {174, 768},
         {334, 768}},
    };
    constexpr int SpawnPresetCount =
        static_cast<int>(sizeof(MonsterSpawnPresets) / sizeof(MonsterSpawnPresets[0]));
    constexpr double SpawnSpacing = 136;

    double DistanceSquared(Position a, Position b)
    {
        const double x = a.x - b.x, y = a.y - b.y;
        return x * x + y * y;
    }

    double Road(double coordinate)
    {
        return 32 + std::round((coordinate - 32) / 384) * 384;
    }

    WorldSociety::Position WalkingLane(const WorldSociety::Person& person)
    {
        if (person.job == WorldSociety::Job::Machine)
        {
            return {0, 0};
        }
        // Stable per-person lanes; never reroll a side at a corner or while avoiding a neighbor.
        return {(static_cast<int>(person.id % 3) - 1) * 20.0,
                (static_cast<int>((person.id * 2) % 3) - 1) * 20.0};
    }

    bool CrowdStreet(WorldSociety::Position p)
    {
        const double roadX = Road(p.x);
        const double roadY = Road(p.y);
        return std::isfinite(p.x) && std::isfinite(p.y) &&
               (std::abs(p.x - roadX) <= 46 || std::abs(p.y - roadY) <= 46);
    }

    bool SameStreet(WorldSociety::Position a, WorldSociety::Position b)
    {
        return (Road(a.x) == Road(b.x) && std::abs(a.x - Road(a.x)) <= 46 &&
                std::abs(b.x - Road(b.x)) <= 46) ||
               (Road(a.y) == Road(b.y) && std::abs(a.y - Road(a.y)) <= 46 && std::abs(b.y - Road(b.y)) <= 46);
    }

    std::wstring ResidentName(size_t index)
    {
        static const wchar_t* names[] = {
            L"Ethan Carter",   L"Oliver Bennett",  L"Charlotte Hayes",  L"William Brooks",
            L"James Parker",   L"Amelia Reed",     L"Noah Harrison",    L"Henry Foster",
            L"Emma Collins",   L"Jack Wilson",     L"Daniel Turner",    L"Sophie Clarke",
            L"Lucas Morgan",   L"George Taylor",   L"Olivia Wright",    L"Benjamin Scott",
            L"Samuel Evans",   L"Grace Walker",    L"Alexander Hughes", L"Thomas Mitchell",
            L"Lily Anderson",  L"Charles Cooper",  L"Jacob Edwards",    L"Alice Ward",
            L"Nathan Bailey",  L"Arthur Thompson", L"Isla Richardson",  L"Edward Morris",
            L"Max Reynolds",   L"Lucy Shaw",       L"Michael Lewis",    L"Joseph Fletcher",
            L"Emily Watson",   L"Oscar Hamilton",  L"Matthew Wood",     L"Chloe Palmer",
            L"David Spencer",  L"Freddie Graham",  L"Hannah Russell",   L"Andrew Dixon",
            L"Leo Hart",       L"Ruby Sinclair",   L"Ryan West",        L"Sebastian Ellis",
            L"Eleanor Knight", L"Owen Marshall",   L"Isaac Dawson",     L"Abigail Stone"};
        const size_t count = sizeof(names) / sizeof(names[0]);
        if (index < count)
        {
            return names[index];
        }
        static const wchar_t* first[] = {L"Aiden",  L"Ella",   L"Caleb", L"Mia",    L"Dylan", L"Zoe",
                                         L"Connor", L"Nora",   L"Aaron", L"Hazel",  L"Evan",  L"Ivy",
                                         L"Finn",   L"Clara",  L"Hugo",  L"Rose",   L"Liam",  L"Violet",
                                         L"Miles",  L"Stella", L"Theo",  L"Audrey", L"Wyatt", L"Claire"};
        static const wchar_t* last[] = {L"Whitmore", L"Ashford", L"Prescott", L"Hawthorne",
                                        L"Kingsley", L"Fairfax", L"Langley"};
        const size_t extra = index - count;
        return std::wstring(first[extra % 24]) + L" " + last[(extra / 24) % 7];
    }
} // namespace

double WorldSociety::Distance(Position a, Position b)
{
    return std::hypot(a.x - b.x, a.y - b.y);
}

void WorldSociety::Reset(unsigned seed)
{
    ClearLock();
    impactCount = 0;
    random.seed(seed);
    people.clear();
    walkingNeighbors.clear();
    events.clear();
    noticeUntil = 0;
    materialDrops.clear();
    materials = {};
    nextMaterial = 1;
    huntExperience = 0;
    houses.clear();
    letters.clear();
    towns = {{L"새벽 정비촌", {32, 32}, 6000, 100, 8},     {L"유리 시장", {2720, 32}, 6000, 100, 12},
             {L"경계 연구촌", {32, 2720}, 6000, 100, 10},  {L"녹슨 항구", {-2656, 32}, 6000, 100, 11},
             {L"바람 교역소", {32, -2656}, 6000, 100, 13}, {L"황혼 공방촌", {2720, 2720}, 6000, 100, 10},
             {L"푸른 쉼터", {-2656, 2720}, 6000, 100, 14}};
    nextId = 1;
    selected = 0;
    accumulator = 0;
    economyTimer = 0;
    time = 0;
    arrivalTime = 0;
    projectEnded = false;
    trades = respawns = 0;
    deliveredLetters = migrations = 0;
    nextLetter = 1;
    pk = false;
    tradingTarget = 0;
    conversationTarget = 0;
    questClient = 0;
    questClientReserve = 0;
    Person player;
    player.id = nextId++;
    player.name = L"현장 요원";
    player.job = Job::Player;
    player.gold = 60;
    people.push_back(player);
    for (int home = 0; home < static_cast<int>(towns.size()); ++home)
    {
        towns[home].learning = .25f + static_cast<float>((home * 3) % 7) * .11f;
        int lot = 0;
        for (int cy = -2; cy < 2; ++cy)
        {
            for (int cx = -2; cx < 2; ++cx)
            {
                if (cx == 0 && cy == 0)
                {
                    continue;
                }
                for (int j = 0; j < 2; ++j)
                {
                    for (int i = 0; i < 2; ++i)
                    {
                        if (lot++ % 3 == 2)
                        {
                            continue;
                        }
                        House house;
                        house.id = static_cast<int>(houses.size());
                        house.town = home;
                        const auto center = towns[home].position;
                        house.position = {center.x - 32 + cx * 384 + 91 + i * 148,
                                          center.y - 32 + cy * 384 + 91 + j * 148};
                        house.entrance = {house.position.x + 45,
                                          center.y - 32 + cy * 384 + (j == 0 ? 70 : 370)};
                        houses.push_back(house);
                    }
                }
            }
        }
        for (int index = 0; index < ResidentsPerTown; ++index)
        {
            Person person;
            person.id = nextId++;
            person.name = ResidentName(static_cast<size_t>(home) * ResidentsPerTown + index);
            person.home = person.market = home;
            person.job = index < 10   ? Job::Hunter
                         : index < 18 ? Job::Merchant
                         : index < 22 ? Job::Raider
                         : index < 28 ? Job::Seeker
                                      : Job::Courier;
            person.house = home * HousesPerTown + index;
            houses[person.house].owner = person.id;
            person.position = houses[person.house].entrance;
            if (index < 2 || person.job == Job::Courier)
            {
                const int slot = index < 6 ? index : 6 + index - 28;
                person.position = towns[home].position;
                person.position.x += (slot % 3 - 1) * 40;
                person.position.y += (slot / 3 - 1) * 40;
            }
            else if (person.job == Job::Hunter)
            {
                constexpr Position starts[] = {{-384, 0},    {0, -384},   {384, 0},    {0, 384},
                                               {-384, -384}, {384, -384}, {-384, 384}, {384, 384}};
                const auto center = towns[home].position;
                const auto offset = starts[index - 2];
                person.position = {center.x + offset.x, center.y + offset.y};
            }
            person.previousPosition = person.position;
            person.gold = 50 + static_cast<int>(random() % 50);
            person.greed = person.job == Job::Merchant ? .9f : .45f;
            person.violence = person.job == Job::Raider ? .9f : .08f;
            person.wisdom = person.job == Job::Seeker ? .95f : person.job == Job::Courier ? .6f : .2f;
            person.cargo = person.job == Job::Merchant ? 3 : 0;
            person.actionTime = person.job == Job::Hunter ? index * 1.35f : index * .4f;
            person.destination = person.position;
            person.postalRoute = index % 2;
            person.migrationCooldown = 25 + static_cast<float>(random() % 30);
            people.push_back(person);
        }
        const int spawnPreset = std::uniform_int_distribution<int>(0, SpawnPresetCount - 1)(random);
        for (int index = 0; index < MonstersPerTown; ++index)
        {
            Person machine;
            machine.id = nextId++;
            machine.job = Job::Machine;
            machine.home = machine.market = home;
            PlaceMonster(machine, spawnPreset);
            machine.health = machine.maxHealth = 45;
            machine.gold = 0;
            people.push_back(machine);
        }
    }
    RefreshNews();
    for (auto& person : people)
    {
        if (person.job != Job::Machine)
        {
            person.news = towns[person.home].news;
        }
    }
    Log(L"새벽 정비촌 도착. E 판매 / T 치료 / Y 상인 강화 메뉴 / K PK 전환 / N 인물 관찰");
}

WorldSociety::Position WorldSociety::HuntingGround(int home) const
{
    const auto p = towns[home].position;
    return {p.x + 1152, p.y};
}

void WorldSociety::PlaceMonster(Person& monster, int preferredPreset)
{
    const auto& row = MonsterWeights[monster.home];
    std::discrete_distribution<int> kind(row, row + 3);
    const int type = kind(random);
    monster.monsterKind = static_cast<MonsterKind>(type);
    monster.name = std::wstring(MonsterName(monster.monsterKind)) + L" " + std::to_wstring(monster.id);

    // Gather neighbors once, then score only the predefined sites with squared distances.
    const auto center = HuntingGround(monster.home);
    std::vector<const Person*> neighbors;
    for (const auto& other : people)
    {
        if (other.job == Job::Machine && other.home == monster.home && other.id != monster.id)
        {
            neighbors.push_back(&other);
        }
    }
    if (preferredPreset < 0)
    {
        preferredPreset = std::uniform_int_distribution<int>(0, SpawnPresetCount - 1)(random);
    }
    constexpr int sites = static_cast<int>(sizeof(MonsterSpawnPresets[0]) / sizeof(Position));
    const int first = std::uniform_int_distribution<int>(0, sites - 1)(random);
    double best = -1;
    Position spawn = center;
    for (int attempt = 0; attempt < SpawnPresetCount && best < SpawnSpacing * SpawnSpacing; ++attempt)
    {
        const auto& preset = MonsterSpawnPresets[(preferredPreset + attempt) % SpawnPresetCount];
        for (int i = 0; i < sites; ++i)
        {
            const auto offset = preset[(first + i) % sites];
            const Position candidate{center.x + offset.x, center.y + offset.y};
            double clearance = monster.incarnation
                                   ? (std::min)(256.0 * 256, DistanceSquared(candidate, monster.position))
                                   : 256.0 * 256;
            for (const auto* other : neighbors)
            {
                clearance = (std::min)(clearance, DistanceSquared(candidate, other->position));
                clearance = (std::min)(clearance, DistanceSquared(candidate, other->destination));
            }
            if (clearance > best)
            {
                best = clearance;
                spawn = candidate;
            }
        }
    }
    monster.position = monster.previousPosition = monster.destination = spawn;
    monster.movement = {};
}

int WorldSociety::NearestTown(Position position) const
{
    int nearest = -1;
    double best = (std::numeric_limits<double>::max)();
    for (size_t i = 0; i < towns.size(); ++i)
    {
        const double distance = DistanceSquared(position, towns[i].position);
        if (distance < best)
        {
            nearest = static_cast<int>(i);
            best = distance;
        }
    }
    return nearest;
}

int WorldSociety::TownAt(Position position) const
{
    for (size_t i = 0; i < towns.size(); ++i)
    {
        if (std::abs(position.x - towns[i].position.x) <= TownHalfExtent &&
            std::abs(position.y - towns[i].position.y) <= TownHalfExtent)
        {
            return static_cast<int>(i);
        }
    }
    return -1;
}

void WorldSociety::LogPlayer(const std::wstring& text)
{
    Log(text);
    playerNotice = text;
    noticeUntil = time + 3;
}

void WorldSociety::Log(const std::wstring& text)
{
    events.push_front(L"[" + std::to_wstring(static_cast<int>(time)) + L"초] " + text);
    while (events.size() > 4)
    {
        events.pop_back();
    }
}

const std::vector<WorldSociety::House>& WorldSociety::Houses() const
{
    return houses;
}

const std::vector<WorldSociety::Letter>& WorldSociety::Letters() const
{
    return letters;
}

int WorldSociety::DeliveredLetters() const
{
    return deliveredLetters;
}

int WorldSociety::Migrations() const
{
    return migrations;
}

int WorldSociety::Residents(int town) const
{
    return static_cast<int>(std::count_if(people.begin(), people.end(),
                                          [town](const Person& person)
                                          {
                                              return person.alive && person.home == town &&
                                                     person.job != Job::Machine && person.job != Job::Player;
                                          }));
}

int WorldSociety::DistrictAt(std::int64_t chunkX, std::int64_t chunkY) const
{
    for (size_t i = 0; i < towns.size(); ++i)
    {
        const auto x = static_cast<std::int64_t>(std::floor(towns[i].position.x / 384));
        const auto y = static_cast<std::int64_t>(std::floor(towns[i].position.y / 384));
        if (chunkX >= x - 2 && chunkX < x + 2 && chunkY >= y - 2 && chunkY < y + 2)
        {
            return static_cast<int>(i);
        }
    }
    return -1;
}

WorldSociety::Position WorldSociety::HomePosition(const Person& person) const
{
    return person.house >= 0 ? houses[person.house].entrance : towns[person.home].position;
}

WorldSociety::News WorldSociety::Observe(int town) const
{
    News report;
    report.town = town;
    report.residents = Residents(town);
    report.gold = towns[town].gold;
    report.stock = towns[town].stock;
    report.price = towns[town].price;
    report.safety = towns[town].safety;
    report.learning = towns[town].learning;
    report.observedAt = time;
    return report;
}

void WorldSociety::MergeNews(std::vector<News>& reports, const News& report)
{
    for (auto& known : reports)
    {
        if (known.town == report.town)
        {
            if (known.observedAt < report.observedAt)
            {
                known = report;
            }
            return;
        }
    }
    reports.push_back(report);
}

void WorldSociety::RefreshNews()
{
    for (size_t i = 0; i < towns.size(); ++i)
    {
        // Only this town's own report changes; remote news needs a physical carrier.
        MergeNews(towns[i].news, Observe(static_cast<int>(i)));
    }
}

void WorldSociety::ShareNews(Person& person, int town)
{
    if (town < 0 || (person.job == Job::Courier && person.mailId != 0 && town != person.home))
    {
        return;
    }
    for (const auto& report : person.news)
    {
        MergeNews(towns[town].news, report);
    }
    for (const auto& report : towns[town].news)
    {
        MergeNews(person.news, report);
    }
}

double WorldSociety::TownScore(const Person& person, const News& report) const
{
    const double prosperity = (std::min)(1.5, report.gold / (120.0 * (std::max)(1, report.residents)));
    return person.greed * (.4 * report.price / 14 + .25 * prosperity) + person.wisdom * report.learning +
           person.violence * (1 - report.safety + .2 * prosperity) +
           (1 - person.violence) * report.safety * .4;
}

bool WorldSociety::TryMigration(Person& person)
{
    const int departing = static_cast<int>(std::count_if(people.begin(), people.end(),
                                                         [&](const Person& resident)
                                                         {
                                                             return resident.home == person.home &&
                                                                    resident.migrationTarget >= 0;
                                                         }));
    const int localCouriers = static_cast<int>(std::count_if(people.begin(), people.end(),
                                                             [&](const Person& resident)
                                                             {
                                                                 return resident.alive &&
                                                                        resident.home == person.home &&
                                                                        resident.job == Job::Courier &&
                                                                        resident.migrationTarget < 0;
                                                             }));
    if (person.migrationTarget >= 0 || person.migrationCooldown > 0 ||
        (person.job == Job::Courier && localCouriers <= 1) || TownAt(person.position) != person.home ||
        Residents(person.home) - departing <= 24)
    {
        return false;
    }
    double bestScore = TownScore(person, Observe(person.home)) + .12;
    int destination = -1;
    const int populationLimit = projectEnded ? HousesPerTown : 36;
    for (const auto& report : person.news)
    {
        if (report.town == person.home || time - report.observedAt > 180 ||
            report.residents >= populationLimit)
        {
            continue;
        }
        const double distance = Distance(towns[person.home].position, towns[report.town].position);
        const double score = TownScore(person, report) - distance / TownSpacing * .025;
        if (score > bestScore)
        {
            const int reserved =
                static_cast<int>(std::count_if(houses.begin(), houses.end(),
                                               [&](const House& house)
                                               {
                                                   return house.town == report.town && house.reservedBy != 0;
                                               }));
            if (Residents(report.town) + reserved < populationLimit)
            {
                bestScore = score;
                destination = report.town;
            }
        }
    }
    if (destination >= 0)
    {
        for (auto& house : houses)
        {
            if (house.town == destination && house.owner == 0 && house.reservedBy == 0)
            {
                house.reservedBy = person.id;
                person.migrationTarget = destination;
                person.reservedHouse = house.id;
                person.activity = Activity::Migrate;
                person.destination = house.entrance;
                Log(person.name + L": 소식을 듣고 " + towns[destination].name + L" 이사 출발");
                return true;
            }
        }
    }
    person.migrationCooldown = 15;
    return false;
}

void WorldSociety::CancelMigration(Person& person)
{
    if (person.reservedHouse >= 0)
    {
        houses[person.reservedHouse].reservedBy = 0;
    }
    person.reservedHouse = person.migrationTarget = -1;
    person.migrationCooldown = 60;
}

void WorldSociety::CompleteMigration(Person& person)
{
    auto& next = houses[person.reservedHouse];
    houses[person.house].owner = 0;
    next.owner = person.id;
    next.reservedBy = 0;
    person.house = next.id;
    person.home = person.market = next.town;
    person.reservedHouse = person.migrationTarget = -1;
    person.migrationCooldown = 180;
    person.homeTimer = 0;
    person.activity = Activity::Home;
    person.deadTime = 0;
    ++migrations;
    RefreshNews();
    ShareNews(person, person.home);
    Log(person.name + L": " + towns[person.home].name + L" 집 #" + std::to_wstring(person.house + 1) +
        L" 입주 완료");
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
    if (person.job == Job::Player)
    {
        LogPlayer(L"부품 " + std::to_wstring(count) + L"개 판매 · +" + std::to_wstring(count * town.price) +
                  L" Cr");
    }
    else
    {
        Log(person.name + L" (" + JobName(person.job) + L") #" + std::to_wstring(person.id) + L" → " +
            town.name + L": 부품 " + std::to_wstring(count) + L"개 판매");
    }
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

void WorldSociety::PostalStep(Person& person, float dt)
{
    person.migrationCooldown = (std::max)(0.0f, person.migrationCooldown - dt);
    if (person.health < person.maxHealth * .45f ||
        (person.activity == Activity::Rest && person.health < person.maxHealth * .9f))
    {
        person.activity = Activity::Rest;
        person.destination = HomePosition(person);
        Move(person, person.destination, dt);
        if (Distance(person.position, person.destination) <= 8)
        {
            person.health = (std::min)(person.maxHealth, person.health + dt * 8);
        }
        return;
    }
    if (person.migrationTarget >= 0)
    {
        person.activity = Activity::Migrate;
        person.destination = houses[person.reservedHouse].entrance;
        Move(person, person.destination, dt);
        if (Distance(person.position, person.destination) <= 8)
        {
            CompleteMigration(person);
        }
        return;
    }
    if (person.mailId != 0)
    {
        auto found = std::find_if(letters.begin(), letters.end(),
                                  [&](const Letter& letter)
                                  {
                                      return letter.id == person.mailId;
                                  });
        if (found != letters.end())
        {
            person.activity = Activity::Deliver;
            person.destination = towns[found->destination].position;
            Position waypoint = person.destination;
            const auto origin = towns[found->origin].position;
            if (std::abs(origin.y - person.destination.y) < 1 && person.postalLeg < 2)
            {
                // The postal road bypasses the hunting strip on the next parallel street.
                waypoint = {person.postalLeg == 0 ? origin.x : person.destination.x, origin.y + 384};
            }
            Move(person, waypoint, dt);
            if (Distance(person.position, waypoint) <= 8 && Distance(waypoint, person.destination) > 1)
            {
                ++person.postalLeg;
            }
            if (Distance(person.position, person.destination) <= 8)
            {
                for (const auto& report : found->reports)
                {
                    MergeNews(towns[found->destination].news, report);
                }
                found->deliveredAt = time;
                ++deliveredLetters;
                person.mailId = 0;
                ShareNews(person, found->destination);
                person.activity = Activity::Home;
                person.homeTimer = 0;
                person.destination = HomePosition(person);
                Log(person.name + L": 편지 배달 완료 → " + towns[found->destination].name);
            }
            return;
        }
        person.mailId = 0;
    }
    if (person.activity == Activity::Home)
    {
        person.destination = HomePosition(person);
        Move(person, person.destination, dt);
        if (Distance(person.position, person.destination) <= 8)
        {
            person.homeTimer += dt;
            if (person.homeTimer >= 3)
            {
                person.homeTimer = 0;
                person.activity = Activity::ReturnHome;
            }
        }
        return;
    }
    person.activity = Activity::ReturnHome;
    person.destination = towns[person.home].position;
    Move(person, person.destination, dt);
    if (Distance(person.position, person.destination) > 8)
    {
        return;
    }
    ShareNews(person, person.home);
    if (TryMigration(person))
    {
        return;
    }
    std::vector<int> neighbors;
    for (size_t i = 0; i < towns.size(); ++i)
    {
        const auto a = towns[person.home].position, b = towns[i].position;
        if (std::abs(std::abs(a.x - b.x) + std::abs(a.y - b.y) - TownSpacing) < 1)
        {
            neighbors.push_back(static_cast<int>(i));
        }
    }
    if (neighbors.empty())
    {
        return;
    }
    if (letters.size() >= 128)
    {
        letters.erase(std::remove_if(letters.begin(), letters.end(),
                                     [](const Letter& letter)
                                     {
                                         return letter.deliveredAt >= 0;
                                     }),
                      letters.end());
    }
    Letter letter;
    letter.id = nextLetter++;
    letter.courier = person.id;
    letter.origin = person.home;
    letter.destination = neighbors[person.postalRoute++ % neighbors.size()];
    letter.sentAt = time;
    letter.reports = towns[person.home].news;
    person.mailId = letter.id;
    person.postalLeg = 0;
    person.activity = Activity::Deliver;
    person.destination = towns[letter.destination].position;
    letters.push_back(std::move(letter));
}

void WorldSociety::Decide(Person& person)
{
    if (person.job == Job::Machine)
    {
        person.activity = Activity::Hunt;
        return;
    }
    if (person.health < person.maxHealth * .45f ||
        (person.activity == Activity::Rest && person.health < person.maxHealth * .9f))
    {
        person.activity = Activity::Rest;
        person.destination = HomePosition(person);
        return;
    }
    if (person.migrationTarget >= 0)
    {
        person.activity = Activity::Migrate;
        person.destination = houses[person.reservedHouse].entrance;
        return;
    }
    if (person.activity == Activity::Home)
    {
        return;
    }
    if (TryMigration(person))
    {
        return;
    }
    if (person.homeTimer >= 65 + person.id % 30 && Distance(person.position, person.destination) <= 8 &&
        (person.job != Job::Merchant || person.activity != Activity::Trade || person.cargo == 0))
    {
        person.activity = Activity::Home;
        person.destination = HomePosition(person);
        person.deadTime = 0;
        return;
    }
    const float raidScore = person.violence * 1.4f;
    const float tradeScore = person.greed + (person.cargo >= 4 ? 1.0f : 0.0f);
    const float reflectScore = person.wisdom;
    const auto previousActivity = person.activity;
    const auto previousDestination = person.destination;
    if (person.cargo > 0 && tradeScore > raidScore && tradeScore > reflectScore)
    {
        person.activity = Activity::Trade;
        person.destination = WorkPosition(person, towns[person.market].position, false);
    }
    else if (raidScore > .8f)
    {
        person.activity = Activity::Raid;
        person.destination = WorkPosition(person, HuntingGround(person.home), true);
    }
    else if (reflectScore > .7f)
    {
        person.activity = Activity::Reflect;
        person.destination = HomePosition(person);
    }
    else if (person.job == Job::Merchant)
    {
        // A robbed merchant can recover starting capital by salvaging, rather than staying broke forever.
        if (person.gold < 9 && person.cargo == 0)
        {
            person.activity = Activity::Hunt;
            person.destination = WorkPosition(person, HuntingGround(person.home), true);
        }
        else
        {
            person.activity = Activity::Trade;
            person.destination = WorkPosition(person, towns[person.market].position, false);
        }
    }
    else
    {
        person.activity = Activity::Hunt;
        person.destination = WorkPosition(person, HuntingGround(person.home), true);
    }
    if (person.activity == previousActivity && Distance(person.position, previousDestination) > 8)
    {
        // Behavior timers and news polling must not replace an unfinished work destination.
        person.destination = previousDestination;
    }
    else
    {
        person.movement.task = person.activity == Activity::Trade ||
                               ((person.activity == Activity::Hunt || person.activity == Activity::Raid) &&
                                Distance(person.position, HuntingGround(person.home)) > 320);
    }
}

void WorldSociety::GatherWalkingNeighbors()
{
    walkingNeighbors.clear();
    walkingNeighbors.reserve(people.size());
    for (size_t index = 0; index < people.size(); ++index)
    {
        const auto& person = people[index];
        if (person.alive && person.health > 0 && person.job != Job::Player && person.job != Job::Machine)
        {
            walkingNeighbors.push_back({person.previousPosition, index, person.incarnation});
        }
    }
    std::sort(walkingNeighbors.begin(), walkingNeighbors.end(),
              [&](const WalkingNeighbor& a, const WalkingNeighbor& b)
              {
                  return a.position.x != b.position.x ? a.position.x < b.position.x
                                                      : people[a.index].id < people[b.index].id;
              });
}

WorldSociety::Position WorldSociety::WalkingStep(const Person& person, Position toward, double budget) const
{
    const auto origin = person.position;
    const double distance = Distance(origin, toward);
    if (person.job == Job::Machine)
    {
        const double amount = distance > .001 ? (std::min)(1.0, budget / distance) : 0;
        return {origin.x + (toward.x - origin.x) * amount, origin.y + (toward.y - origin.y) * amount};
    }
    constexpr double radius = 36;
    const Position forward =
        distance > .001 ? Position{(toward.x - origin.x) / distance, (toward.y - origin.y) / distance}
                        : Position{0, 0};
    Position separation{0, 0};
    const auto first = std::lower_bound(walkingNeighbors.begin(), walkingNeighbors.end(), origin.x - radius,
                                        [](const WalkingNeighbor& neighbor, double left)
                                        {
                                            return neighbor.position.x < left;
                                        });
    for (auto it = first; it != walkingNeighbors.end() && it->position.x <= origin.x + radius; ++it)
    {
        const auto& other = people[it->index];
        if (other.id == person.id || !other.alive || other.incarnation != it->incarnation ||
            std::abs(origin.y - it->position.y) >= radius)
        {
            continue;
        }
        Position away{origin.x - it->position.x, origin.y - it->position.y};
        const double gap = std::hypot(away.x, away.y);
        if (gap >= radius)
        {
            continue;
        }
        if (gap > .001)
        {
            away.x /= gap;
            away.y /= gap;
        }
        else
        {
            // Exact overlap needs an antisymmetric direction, not identical random choices.
            const auto low = (std::min)(person.id, other.id), high = (std::max)(person.id, other.id);
            const double angle = ((low * 17 + high * 31) % 8) * .785398163397448 + .392699081698724;
            const double sign = person.id < other.id ? 1.0 : -1.0;
            away = {std::cos(angle) * sign, std::sin(angle) * sign};
        }
        const double weight = 1 - gap / radius;
        separation.x += away.x * weight;
        separation.y += away.y * weight;
        const double ahead = -(away.x * forward.x + away.y * forward.y) * gap;
        const double lateral = std::abs(away.x * forward.y - away.y * forward.x) * gap;
        if (ahead > 0 && lateral < 12)
        {
            // Pass on a consistent side instead of stopping directly behind the same pedestrian.
            separation.x -= forward.y * weight * .6;
            separation.y += forward.x * weight * .6;
        }
    }
    Position direction = separation;
    if (distance > .001)
    {
        const double along =
            (std::max)(.25, (std::min)(1.0, 1 + 1.4 * (separation.x * forward.x + separation.y * forward.y)));
        const double side =
            (std::max)(-.8, (std::min)(.8, 1.4 * (-separation.x * forward.y + separation.y * forward.x))) *
            (std::min)(1.0, distance / 24);
        direction = {forward.x * along - forward.y * side, forward.y * along + forward.x * side};
        budget = (std::min)(budget, distance);
    }
    const double length = std::hypot(direction.x, direction.y);
    if (length > 1)
    {
        direction.x /= length;
        direction.y /= length;
    }
    const Position candidate{origin.x + direction.x * budget, origin.y + direction.y * budget};
    const Position midpoint{(origin.x + candidate.x) * .5, (origin.y + candidate.y) * .5};
    if (CrowdStreet(origin) && CrowdStreet(midpoint) && CrowdStreet(candidate))
    {
        return candidate;
    }
    // Keep the planned street segment if avoidance would leave its walkable corridor.
    const Position planned{origin.x + forward.x * budget, origin.y + forward.y * budget};
    const Position plannedMiddle{(origin.x + planned.x) * .5, (origin.y + planned.y) * .5};
    return !CrowdStreet(origin) || (CrowdStreet(plannedMiddle) && CrowdStreet(planned)) ? planned : origin;
}

void WorldSociety::Move(Person& person, Position target, float dt, bool trackProgress, double monsterSpeed)
{
    auto& movement = person.movement;
    if (Distance(person.position, target) <= 8)
    {
        movement.initialized = false;
        movement.stalled = 0;
        movement.progress = person.position;
        return;
    }
    const auto road = Road;
    const auto lane = WalkingLane(person);
    const bool changed = !movement.initialized || Distance(movement.target, target) > .1;
    if (changed)
    {
        movement.initialized = true;
        movement.target = target;
        movement.origin = movement.progress = person.position;
        movement.stage = 0;
        movement.stalled = 0;
        movement.horizontalFirst = std::abs(person.position.y - road(person.position.y)) <=
                                   std::abs(person.position.x - road(person.position.x));
    }
    if (trackProgress && Distance(person.position, target) > 8)
    {
        if (Distance(person.position, movement.progress) >= 1)
        {
            movement.progress = person.position;
            movement.stalled = 0;
        }
        else
        {
            movement.stalled += dt;
        }
        if (movement.stalled >= 3)
        {
            // Retry a different street ordering, keeping deliveries, homes and markets intact.
            movement.origin = movement.progress = person.position;
            movement.horizontalFirst = !movement.horizontalFirst;
            movement.stage = 0;
            movement.stalled = 0;
            ++movement.recoveries;
        }
    }
    else
    {
        movement.stalled = 0;
        movement.progress = person.position;
    }
    const auto origin = movement.origin;
    const Position horizontal[] = {{origin.x, road(origin.y) + lane.y},
                                   {road(target.x) + lane.x, road(origin.y) + lane.y},
                                   {road(target.x) + lane.x, target.y},
                                   target};
    const Position vertical[] = {{road(origin.x) + lane.x, origin.y},
                                 {road(origin.x) + lane.x, road(target.y) + lane.y},
                                 {target.x, road(target.y) + lane.y},
                                 target};
    const bool sameStreet = movement.horizontalFirst ? road(origin.y) == road(target.y) &&
                                                           std::abs(origin.y - road(origin.y)) <= 46 &&
                                                           std::abs(target.y - road(target.y)) <= 46
                                                     : road(origin.x) == road(target.x) &&
                                                           std::abs(origin.x - road(origin.x)) <= 46 &&
                                                           std::abs(target.x - road(target.x)) <= 46;
    const Position straight[] = {target, target, target, target};
    const Position alongHorizontal[] = {
        {origin.x, road(origin.y) + lane.y}, {target.x, road(origin.y) + lane.y}, target, target};
    const Position alongVertical[] = {
        {road(origin.x) + lane.x, origin.y}, {road(origin.x) + lane.x, target.y}, target, target};
    const Position* points = movement.horizontalFirst ? horizontal : vertical;
    if (sameStreet)
    {
        points = Distance(origin, target) <= 64 ? straight
                 : movement.horizontalFirst     ? alongHorizontal
                                                : alongVertical;
    }
    const double speed = person.job == Job::Machine   ? monsterSpeed
                         : person.job == Job::Courier ? 95
                         : person.job == Job::Raider  ? 73
                                                      : 60;
    const double pace = person.job == Job::Machine ? 1 : .90 + (person.id * 37 % 11) * .01;
    double budget = speed * pace * dt;
    // At most four segments; consume the remaining step at corners without a one-tick stop.
    while (movement.stage < 4 && budget > 0)
    {
        const auto waypoint = points[movement.stage];
        const double distance = Distance(person.position, waypoint);
        if (distance <= .01 || (movement.stage < 3 && distance <= 4))
        {
            ++movement.stage;
            continue;
        }
        const double step = (std::min)(distance, budget);
        const auto previous = person.position;
        person.position = WalkingStep(person, waypoint, step);
        const double moved = Distance(previous, person.position);
        budget -= moved;
        if (Distance(person.position, waypoint) <= .01)
        {
            ++movement.stage;
        }
        else
        {
            break; // Avoidance keeps the same route segment; it cannot consume more than this tick's budget.
        }
    }
}

WorldSociety::Position WorldSociety::WorkPosition(const Person& person, Position center, bool patrol) const
{
    const auto slot = patrol ? (person.id * 7 + person.behavior.cycle * 5) % 13 : person.id % 15;
    center.x += patrol ? (static_cast<int>(slot) - 4) * 24 : (static_cast<int>(slot) - 7) * 32;
    center.y += WalkingLane(person).y;
    if (patrol && person.job == Job::Hunter)
    {
        center.y += (static_cast<int>((person.id / 2) % 3) - 1) * 384;
    }
    return center;
}

bool WorldSociety::CrowdDirection(const Person& person, double heading, Position& direction) const
{
    // Use the start-of-step positions so crowd response does not depend on update order.
    constexpr double enter = 32, desired = 44;
    constexpr double step = 8;
    const auto origin = person.previousPosition;
    std::vector<Position> neighbors;
    bool crowded = false;
    for (const auto& other : people)
    {
        if (!other.alive || other.health <= 0 || other.id == person.id || other.job == Job::Player ||
            other.job == Job::Machine)
        {
            continue;
        }
        const double dx = origin.x - other.previousPosition.x, dy = origin.y - other.previousPosition.y;
        if (std::abs(dx) >= desired + step || std::abs(dy) >= desired + step)
        {
            continue;
        }
        const double distance = std::hypot(dx, dy);
        crowded = crowded || distance < enter;
        if (distance >= desired + step)
        {
            continue;
        }
        neighbors.push_back(other.previousPosition);
    }
    if (!crowded)
    {
        return false;
    }
    const auto penalty = [&](Position p)
    {
        double total = 0;
        for (const auto neighbor : neighbors)
        {
            const double overlap = (std::max)(0.0, desired - Distance(p, neighbor));
            total += overlap * overlap;
        }
        return total;
    };
    const double initial = penalty(origin);
    for (int candidateIndex = 0; candidateIndex < 8; ++candidateIndex)
    {
        const double angle = heading + candidateIndex * .785398163397448;
        const Position candidate{origin.x + std::cos(angle) * step, origin.y + std::sin(angle) * step};
        const Position midpoint{(origin.x + candidate.x) * .5, (origin.y + candidate.y) * .5};
        if (!CrowdStreet(origin) || !CrowdStreet(midpoint) || !CrowdStreet(candidate))
        {
            continue;
        }
        const double score = penalty(candidate);
        if (score + .001 < initial)
        {
            direction = {std::cos(angle), std::sin(angle)};
            return true;
        }
    }
    return false;
}

void WorldSociety::ConsiderCrowd(Person& person, float dt)
{
    auto& state = person.behavior;
    if (state.settleTime > 0 || state.crowdCooldown > 0)
    {
        return;
    }
    const bool stopping = state.waiting || state.remaining < 0 || state.remaining <= dt ||
                          Distance(person.position, person.destination) <= 8;
    if (!stopping)
    {
        return; // Do not interrupt a normal movement leg just for spacing.
    }
    bool crowded = false;
    for (const auto& other : people)
    {
        if (other.id != person.id && other.alive && other.health > 0 && other.job != Job::Player &&
            other.job != Job::Machine && Distance(person.previousPosition, other.previousPosition) < 32)
        {
            crowded = true;
            break;
        }
    }
    if (!crowded)
    {
        return;
    }
    const bool move = NpcBehavior::MoveForCrowdRoll(random());
    Position direction{0, 0};
    if (move)
    {
        const double angle = (random() % 65536) * (6.283185307179586 / 65536);
        const float duration = 2 + static_cast<float>(random() % 3001) / 1000;
        if (CrowdDirection(person, angle, direction))
        {
            NpcBehavior::BeginCrowd(state, true, duration, static_cast<float>(direction.x),
                                    static_cast<float>(direction.y));
            return;
        }
    }
    NpcBehavior::BeginCrowd(state, false, 3); // Also wait when no safe exit exists.
}

void WorldSociety::MoveCrowd(Person& person, float dt)
{
    const double step = (std::min)(3.6, 36.0 * dt);
    const Position next{person.position.x + person.behavior.crowdX * step,
                        person.position.y + person.behavior.crowdY * step};
    const Position midpoint{(person.position.x + next.x) * .5, (person.position.y + next.y) * .5};
    bool clear = CrowdStreet(person.position) && CrowdStreet(midpoint) && CrowdStreet(next);
    for (const auto& other : people)
    {
        if (other.id == person.id || !other.alive || other.job == Job::Player || other.job == Job::Machine)
        {
            continue;
        }
        const double before = Distance(person.position, other.previousPosition);
        const double after = Distance(next, other.previousPosition);
        if (after < 22 && after + .001 < before)
        {
            clear = false;
            break;
        }
    }
    if (clear)
    {
        person.position = next;
    }
    else
    {
        NpcBehavior::StopCrowd(person.behavior);
    }
}

WorldSociety::Position WorldSociety::QuestClientPosition(int town) const
{
    const auto center = towns[town].position;
    return {center.x, center.y + 20};
}

void WorldSociety::PinQuestClient(std::uint64_t id, int reserve)
{
    questClient = id;
    questClientReserve = reserve;
    for (auto& person : people)
    {
        if (person.id != id || !person.alive)
        {
            continue;
        }
        if (person.migrationTarget >= 0 || person.reservedHouse >= 0)
        {
            CancelMigration(person);
        }
        person.position = person.previousPosition = person.destination = QuestClientPosition(person.home);
        person.activity = Activity::Rest;
        person.behavior = {};
        person.movement = {};
        person.hostile = person.selfDefense = 0;
        // Older saves may have spent the fee while the client was still simulating normal work.
        auto& town = towns[person.home];
        const int funding = (std::min)(town.gold, (std::max)(0, reserve - person.gold));
        town.gold -= funding;
        person.gold += funding;
        break;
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
    if (projectEnded && victim.job == Job::Player)
    {
        return; // The world transfers the incapacitated player to the hospital.
    }
    ++killer.kills;
    const int reserve = victim.id == questClient ? (std::min)(victim.gold, questClientReserve) : 0;
    const bool hunt = killer.job == Job::Player && victim.job == Job::Machine;
    const int limit = (std::numeric_limits<int>::max)();
    const auto payout = static_cast<long long>(victim.gold) - reserve + (hunt ? 6 : 0);
    killer.gold += static_cast<int>((std::min)(payout, static_cast<long long>(limit - killer.gold)));
    if (hunt)
    {
        huntExperience = (std::min)(2400, huntExperience + 8);
        if (materialDrops.size() == MaxMaterialDrops)
        {
            materialDrops.pop_front();
        }
        const int quantity = std::uniform_int_distribution<int>(1, 2)(random);
        materialDrops.push_back({nextMaterial++, victim.position, victim.monsterKind, quantity});
        LogPlayer(L"몬스터 처치 · 경험치 +8 · 골드 +6");
    }
    else
    {
        const auto parts = static_cast<long long>(victim.cargo) + (victim.job == Job::Machine ? 2 : 0);
        killer.cargo += static_cast<int>((std::min)(parts, static_cast<long long>(limit - killer.cargo)));
    }
    victim.gold = reserve;
    victim.cargo = 0;
    if (killer.job != Job::Player)
    {
        killer.maxHealth = (std::min)(180.0f, killer.maxHealth + 2);
    }
    if (victim.job != Job::Machine)
    {
        towns[victim.home].safety = (std::max)(.35f, towns[victim.home].safety - .04f);
        if (projectEnded)
        {
            CancelMigration(victim);
            if (victim.house >= 0)
            {
                houses[victim.house].owner = 0;
                victim.house = -1;
            }
            if (victim.mailId != 0)
            {
                const auto mail = victim.mailId;
                letters.erase(std::remove_if(letters.begin(), letters.end(),
                                             [mail](const Letter& letter)
                                             {
                                                 return letter.id == mail;
                                             }),
                              letters.end());
                victim.mailId = 0;
            }
            Log(victim.name + L" 사망");
            return;
        }
        if (victim.job == Job::Player)
        {
            Log(killer.name + L"에게 자산을 약탈당했습니다.");
        }
        else
        {
            Log(killer.name + L" #" + std::to_wstring(killer.id) + L" → " + victim.name + L" #" +
                std::to_wstring(victim.id) + L" 사망·자산 약탈. 소속 마을에서 즉시 부활합니다.");
        }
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
    if (damage > 0 && (attacker.job == Job::Player || target.job == Job::Player) &&
        impactCount < impacts.size())
    {
        impacts[impactCount++] = {target.position, (std::min)(target.health, damage),
                                  target.job == Job::Player,
                                  target.job == Job::Machine && damage >= target.health,
                                  target.job == Job::Machine ? target.home : -1};
    }
    target.health -= damage;
    if (target.job == Job::Player && attacker.job != Job::Player && damage > 0)
    {
        attacker.selfDefense = 20;
    }
    if (attacker.job == Job::Player)
    {
        target.hostile = 20;
        if (target.job != Job::Machine)
        {
            attacker.violence = (std::min)(1.0f, attacker.violence + .025f);
        }
    }
    if (target.health <= 0)
    {
        Die(target, attacker);
    }
}

void WorldSociety::RevivePlayer()
{
    Revive(Player());
}

void WorldSociety::SetProjectEnded(bool ended)
{
    projectEnded = ended;
}

bool WorldSociety::ProjectEnded() const
{
    return projectEnded;
}

bool WorldSociety::IsExternalArrival(const Person& person) const
{
    return projectEnded && person.job != Job::Player && person.job != Job::Machine &&
           person.id > StartingPopulation;
}

void WorldSociety::RecoverAtHospital(Position entrance)
{
    auto& player = Player();
    Revive(player, true);
    player.position = player.previousPosition = player.destination = entrance;
}

void WorldSociety::Revive(Person& person, bool hospital)
{
    person.behavior = {};
    person.movement = {};
    person.monsterCombat = {};
    if (person.id == conversationTarget || person.job == Job::Player)
    {
        conversationTarget = 0;
    }
    if (person.id == tradingTarget || person.job == Job::Player)
    {
        tradingTarget = 0;
    }
    if (person.id == lockedTarget || person.job == Job::Player)
    {
        ClearLock();
    }
    ++person.incarnation;
    CancelMigration(person);
    person.alive = true;
    person.health = person.maxHealth;
    if (person.job == Job::Machine)
    {
        PlaceMonster(person);
    }
    else
    {
        person.position = person.id == questClient ? QuestClientPosition(person.home) : HomePosition(person);
    }
    // Respawns teleport immediately instead of sliding from the death location.
    person.previousPosition = person.position;
    person.market = person.home;
    person.postalLeg = 0;
    person.cooldown = person.hostile = person.deadTime = person.shotTime = person.actionTime = 0;
    person.selfDefense = 0;
    if (person.job == Job::Player)
    {
        for (auto& other : people)
        {
            other.selfDefense = 0;
        }
    }
    person.activity = person.id == questClient ? Activity::Rest : Activity::Travel;
    person.cooldown = 1;
    if (hospital)
    {
        Log(L"전투 불능 · 새벽 정비촌 병원으로 이송되었습니다.");
        return;
    }
    ++respawns;
    if (person.job != Job::Machine && person.job != Job::Player)
    {
        Log(person.name + L" #" + std::to_wstring(person.id) + L" 마을 부활 · 이름과 직업, 성장 유지");
    }
}

bool WorldSociety::IsRangedMonster(MonsterKind kind)
{
    return kind == MonsterKind::Winged;
}

double WorldSociety::MonsterAttackRange(MonsterKind kind)
{
    return IsRangedMonster(kind) ? 145 : kind == MonsterKind::Armored ? 34 : 28;
}

WorldSociety::Position WorldSociety::CombatStreetTarget(Position target)
{
    const double roadX = Road(target.x), roadY = Road(target.y);
    if (std::abs(target.x - roadX) < std::abs(target.y - roadY))
    {
        target.x = roadX;
    }
    else
    {
        target.y = roadY;
    }
    return target;
}

void WorldSociety::UpdateMonster(Person& monster, Person* target, float dt, float playerDefense,
                                 const CollisionTrace& trace)
{
    auto& combat = monster.monsterCombat;
    if (!target || DistanceSquared(monster.destination, target->position) > 520.0 * 520)
    {
        combat = {};
        auto patrol = monster.destination;
        const double phase = std::fmod(time + (monster.id % 17) * .73, 6.0);
        patrol.x += phase < 3 ? 28 : -28;
        Move(monster, patrol, dt, false);
        return;
    }
    const auto kind = monster.monsterKind;
    const bool ranged = IsRangedMonster(kind);
    const bool attacksPlayer = target->job == Job::Player;
    const double range = MonsterAttackRange(kind);
    const auto clear = [&](Position to, double radius)
    {
        return attacksPlayer && trace ? trace(monster.position, to, radius)
                                      : SameStreet(monster.position, to);
    };
    if (combat.target != target->id || combat.incarnation != target->incarnation)
    {
        combat = {};
        combat.target = target->id;
        combat.incarnation = target->incarnation;
    }
    if (combat.windup > 0)
    {
        combat.windup = (std::max)(0.0f, combat.windup - dt);
        if (combat.windup > 0)
        {
            return;
        }
        const auto origin = monster.position, destination = target->position;
        bool hit = DistanceSquared(origin, destination) <= range * range;
        if (ranged)
        {
            const double dx = combat.aim.x - origin.x, dy = combat.aim.y - origin.y;
            const double lengthSquared = dx * dx + dy * dy;
            const double along =
                lengthSquared > 0
                    ? ((destination.x - origin.x) * dx + (destination.y - origin.y) * dy) / lengthSquared
                    : 0;
            const Position nearest{origin.x + along * dx, origin.y + along * dy};
            hit = hit && along >= 0 && along <= 1 &&
                  DistanceSquared(destination, nearest) <= MonsterBeamRadius * MonsterBeamRadius;
        }
        if (hit && clear(destination, 2))
        {
            const float damage = !attacksPlayer                 ? 3.0f
                                 : ranged                       ? 5.0f
                                 : kind == MonsterKind::Armored ? 9.0f
                                                                : 7.0f;
            Hit(monster, *target, attacksPlayer ? (std::max)(1.0f, damage - playerDefense) : damage);
        }
        monster.shotEnd = combat.aim;
        monster.shotTime = .25f;
        monster.cooldown = ranged ? 1.35f : 1.0f;
        return;
    }
    const double distance = Distance(monster.position, target->position);
    if (distance <= range && clear(target->position, 2))
    {
        if (monster.cooldown <= 0)
        {
            combat.aim = target->position;
            combat.windup = MonsterWindup;
        }
        return;
    }
    const double speed = ranged ? 64 : kind == MonsterKind::Armored ? 72 : 90;
    if (clear(target->position, 8))
    {
        monster.movement.initialized = false;
        monster.position = WalkingStep(monster, target->position, speed * dt);
    }
    else
    {
        Move(monster, CombatStreetTarget(target->position), dt, false, speed);
    }
}

void WorldSociety::Step(float dt, bool playerOutside, float playerDefense, const CollisionTrace& trace)
{
    GatherWalkingNeighbors();
    auto& player = Player();
    time += dt;
    economyTimer += dt;
    if (economyTimer >= 10)
    {
        economyTimer -= 10;
        for (auto& resident : people)
        {
            const int reserve = resident.id == questClient ? questClientReserve : 0;
            if (resident.alive && resident.job != Job::Player && resident.job != Job::Machine &&
                resident.gold > reserve)
            {
                --resident.gold;
                ++towns[resident.home].gold;
            }
        }
        for (auto& town : towns)
        {
            town.safety = (std::min)(1.0f, town.safety + .005f);
        }
        RefreshNews();
    }
    for (auto& person : people)
    {
        person.cooldown = (std::max)(0.0f, person.cooldown - dt);
        person.shotTime = (std::max)(0.0f, person.shotTime - dt);
        person.hostile = (std::max)(0.0f, person.hostile - dt);
        person.selfDefense = (std::max)(0.0f, person.selfDefense - dt);
        if (!person.alive)
        {
            if (!projectEnded || person.job == Job::Machine)
            {
                Revive(person);
            }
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
        if (person.id == questClient)
        {
            person.hostile = person.selfDefense = 0;
            continue;
        }
        const bool interactionHold = (person.id == tradingTarget || person.id == conversationTarget) &&
                                     Distance(person.position, Player().position) <= TradeRange &&
                                     CanTalk(person.id);
        if (person.job == Job::Courier)
        {
            const bool emergency =
                person.hostile > 0 || person.selfDefense > 0 || person.health < person.maxHealth * .45f;
            const bool urgent = person.mailId != 0 || person.migrationTarget >= 0 ||
                                person.activity == Activity::Home || person.activity == Activity::Rest ||
                                person.activity == Activity::ReturnHome;
            if (!emergency && !urgent && !interactionHold)
            {
                ConsiderCrowd(person, dt);
            }
            const auto decision =
                NpcBehavior::Tick(person.behavior, person.id, dt, emergency, interactionHold, urgent);
            if (decision == NpcBehavior::Decision::Separate)
            {
                person.movement.initialized = false;
                MoveCrowd(person, dt);
                continue;
            }
            if (decision == NpcBehavior::Decision::Interact || decision == NpcBehavior::Decision::Idle)
            {
                person.movement.stalled = 0;
                continue;
            }
            PostalStep(person, dt);
            continue;
        }
        person.homeTimer += dt;
        person.migrationCooldown = (std::max)(0.0f, person.migrationCooldown - dt);
        person.actionTime -= dt;
        if (person.actionTime <= 0)
        {
            if (person.job != Job::Machine)
            {
                ShareNews(person, TownAt(person.position));
            }
            Decide(person);
            person.actionTime = 1;
        }
        Person* target = nullptr;
        double nearest = person.job == Job::Machine ? 130 : 220;
        const bool machine = person.job == Job::Machine;
        const bool raider = person.job == Job::Raider && person.activity == Activity::Raid;
        if (playerOutside && player.alive && (machine || raider))
        {
            const double distance = Distance(person.position, player.position);
            const bool pursuing = person.monsterCombat.target == player.id;
            if (distance <= (person.hostile > 0 || pursuing ? 320 : 220) && TownAt(player.position) < 0 &&
                TownAt(person.position) < 0)
            {
                target = &player;
                nearest = distance;
            }
        }
        for (auto& other : people)
        {
            if (target == &player && (machine || raider))
            {
                break;
            }
            if (!other.alive || other.id == person.id || (!playerOutside && other.job == Job::Player))
            {
                continue;
            }
            const double dx = person.position.x - other.position.x;
            const double dy = person.position.y - other.position.y;
            if (dx * dx + dy * dy >= nearest * nearest)
            {
                continue;
            }
            const bool machineEnemy = person.job == Job::Machine && other.job != Job::Machine &&
                                      CrowdStreet(other.position) && TownAt(other.position) < 0;
            const bool hunting =
                person.job != Job::Machine && person.activity == Activity::Hunt && other.job == Job::Machine;
            const bool raiding = person.activity == Activity::Raid && other.job != Job::Machine &&
                                 other.job != Job::Raider && TownAt(other.position) < 0 &&
                                 TownAt(person.position) < 0 && (other.gold > 0 || other.cargo > 0);
            const bool revenge = !machine && other.job == Job::Player && person.hostile > 0;
            const bool defending = other.job == Job::Raider && person.job == Job::Hunter &&
                                   TownAt(person.position) < 0 && TownAt(other.position) < 0;
            const double distance = Distance(person.position, other.position);
            if ((machineEnemy || hunting || raiding || revenge || defending) && distance < nearest)
            {
                nearest = distance;
                target = &other;
            }
        }
        if (machine)
        {
            UpdateMonster(person, target, dt, playerDefense, trace);
            continue;
        }
        const bool urgent = person.migrationTarget >= 0 || person.activity == Activity::Rest ||
                            person.activity == Activity::Reflect || person.activity == Activity::Home ||
                            (person.movement.task && Distance(person.position, person.destination) > 8);
        const bool emergency = target != nullptr || person.hostile > 0 || person.selfDefense > 0 ||
                               person.health < person.maxHealth * .45f;
        if (!emergency && !urgent && !interactionHold)
        {
            ConsiderCrowd(person, dt);
        }
        const auto decision =
            NpcBehavior::Tick(person.behavior, person.id, dt, emergency, interactionHold, urgent);
        if (decision == NpcBehavior::Decision::Separate)
        {
            person.movement.initialized = false;
            MoveCrowd(person, dt);
            continue;
        }
        if (decision == NpcBehavior::Decision::Interact || decision == NpcBehavior::Decision::Idle)
        {
            person.movement.stalled = 0;
            continue;
        }
        // A short local street wander before resuming work gives residents readable stopping points.
        const int town = TownAt(person.position);
        if (decision == NpcBehavior::Decision::Wander && person.activity == Activity::Travel &&
            person.homeTimer < 12 && town >= 0)
        {
            if (Distance(person.position, person.destination) <= 8)
            {
                Position anchor = Distance(person.position, towns[town].position) < 160
                                      ? towns[town].position
                                      : HomePosition(person);
                anchor.x += (static_cast<int>((person.id * 5 + person.behavior.cycle * 3) % 7) - 3) * 32;
                person.destination = anchor;
            }
            Move(person, person.destination, dt);
            if (Distance(person.position, person.destination) <= 8)
            {
                NpcBehavior::Arrive(person.behavior, person.id);
            }
            continue;
        }
        if (target && person.activity != Activity::Rest && person.activity != Activity::Migrate)
        {
            person.movement.initialized = false; // Moving combat targets have a separate route lifetime.
            // NPC fights stay on streets; targets inside buildings cannot be shot through walls.
            const auto clearShot = [&]()
            {
                return target->job == Job::Player && trace ? trace(person.position, target->position, 2)
                                                           : SameStreet(person.position, target->position);
            };
            if (nearest < 85 && clearShot())
            {
                person.position = WalkingStep(person, person.position, 18 * dt);
                if (Distance(person.position, target->position) < 85 && clearShot())
                {
                    const float damage = 9.0f;
                    Hit(person, *target,
                        target->job == Job::Player ? (std::max)(1.0f, damage - playerDefense) : damage);
                }
            }
            else
            {
                Move(person, CombatStreetTarget(target->position), dt, false);
            }
            continue;
        }
        Move(person, person.destination, dt);
        if (Distance(person.position, person.destination) > 8)
        {
            continue;
        }
        person.movement.task = false;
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
                if (town.price <= 10)
                {
                    Buy(person, town);
                }
                std::vector<int> neighbors;
                for (size_t i = 0; i < towns.size(); ++i)
                {
                    if (std::abs(Distance(town.position, towns[i].position) - TownSpacing) < 1)
                    {
                        neighbors.push_back(static_cast<int>(i));
                    }
                }
                // Geographic exploration is allowed; remote prices are learned only on arrival.
                person.market =
                    neighbors.empty() ? townIndex : neighbors[person.postalRoute++ % neighbors.size()];
                // Choose once at the market so a long trip is not redirected at every town border.
                double bestPrice = 0;
                if (person.cargo > 0)
                {
                    for (const auto& report : person.news)
                    {
                        const double score =
                            report.price -
                            Distance(town.position, towns[report.town].position) / TownSpacing * 1.5;
                        if (time - report.observedAt <= 180 && report.price > town.price + 1 &&
                            report.gold >= report.price && score > bestPrice)
                        {
                            bestPrice = score;
                            person.market = report.town;
                        }
                    }
                }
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
        else if (person.activity == Activity::Migrate && person.reservedHouse >= 0)
        {
            CompleteMigration(person);
        }
        else if (person.activity == Activity::Home)
        {
            person.deadTime += dt;
            if (person.deadTime >= 4)
            {
                person.deadTime = person.homeTimer = 0;
                person.activity = Activity::Travel;
                person.actionTime = 0;
            }
        }
        else if (person.activity == Activity::Hunt || person.activity == Activity::Raid ||
                 person.activity == Activity::Travel)
        {
            // Arriving without an enemy must not leave everyone parked at one hunting coordinate.
            NpcBehavior::Arrive(person.behavior, person.id);
            person.actionTime = 0;
        }
    }
}

void WorldSociety::WelcomeArrivals(float dt)
{
    const size_t index = people.size() - StartingPopulation;
    if (index >= FirstArrivalCount)
    {
        return;
    }
    arrivalTime = (std::min)(75.0, arrivalTime + dt);
    if (arrivalTime < 15.0 + index * 30.0)
    {
        return;
    }
    constexpr int town = 2;
    const auto house =
        std::find_if(houses.begin(), houses.end(),
                     [=](const House& candidate)
                     {
                         return candidate.town == town && candidate.owner == 0 && candidate.reservedBy == 0;
                     });
    if (house == houses.end())
    {
        return;
    }
    static const wchar_t* names[] = {L"Maya Whitmore", L"Julian Cross", L"Nina Bell"};
    Person newcomer;
    newcomer.id = nextId++;
    newcomer.name = names[index];
    newcomer.job = index == 1 ? Job::Merchant : Job::Hunter;
    newcomer.home = newcomer.market = town;
    newcomer.house = house->id;
    const auto center = towns[town].position;
    newcomer.position = newcomer.previousPosition = {center.x + 384, center.y - 800};
    newcomer.destination = house->entrance;
    newcomer.movement.task = true;
    newcomer.actionTime = 32;
    newcomer.cargo = index == 1 ? 3 : 0;
    house->owner = newcomer.id;
    people.push_back(std::move(newcomer));
    Log(names[index] + std::wstring(L" · 외부에서 경계 연구촌으로 들어왔습니다."));
}

void WorldSociety::Update(float dt, bool playerOutside, float playerDefense, const CollisionTrace& trace)
{
    if (!std::isfinite(dt) || dt <= 0)
    {
        return;
    }

    accumulator += (std::min)(dt, .5f);
    while (accumulator >= StepSeconds)
    {
        if (projectEnded && playerOutside)
        {
            WelcomeArrivals(StepSeconds);
        }
        // Capture everyone before combat can revive a person later in this step.
        for (auto& person : people)
        {
            person.previousPosition = person.position;
        }
        Step(StepSeconds, playerOutside, playerDefense, trace);
        if (!LockedTarget())
        {
            ClearLock();
        }
        accumulator -= StepSeconds;
    }
}

WorldSociety::Position WorldSociety::RenderPosition(const Person& person) const
{
    if (person.job == Job::Player)
    {
        return person.position;
    }

    const double alpha = (std::max)(0.0f, (std::min)(1.0f, accumulator / StepSeconds));
    return {person.previousPosition.x + (person.position.x - person.previousPosition.x) * alpha,
            person.previousPosition.y + (person.position.y - person.previousPosition.y) * alpha};
}

bool WorldSociety::IsHostile(const Person& person) const
{
    return person.job == Job::Machine || person.hostile > 0 ||
           (person.job == Job::Raider && TownAt(person.position) < 0);
}

bool WorldSociety::CanAttack(std::uint64_t id) const
{
    const auto person = FindPerson(id);
    return Player().alive && person && person->alive && person->health > 0 && person->job != Job::Player &&
           (pk || person->selfDefense > 0 || (TownAt(person->position) < 0 && IsHostile(*person)));
}

bool WorldSociety::CanTalk(std::uint64_t id) const
{
    const auto person = FindPerson(id);
    return Player().alive && person && person->alive && person->health > 0 && person->job != Job::Player &&
           person->job != Job::Machine && person->selfDefense <= 0 && !IsHostile(*person);
}

bool WorldSociety::LockTarget(std::uint64_t id)
{
    if (!CanAttack(id))
    {
        return false;
    }
    const auto person = FindPerson(id);
    lockedTarget = person->id;
    lockedIncarnation = person->incarnation;
    return true;
}

void WorldSociety::ClearLock()
{
    lockedTarget = lockedIncarnation = 0;
}

const WorldSociety::Person* WorldSociety::LockedTarget() const
{
    const auto person = FindPerson(lockedTarget);
    return person && person->incarnation == lockedIncarnation && CanAttack(person->id) ? person : nullptr;
}

bool WorldSociety::Fire(double range, float damage, const std::function<bool(Position, Position)>& clearShot)
{
    auto& player = Player();
    if (!player.alive || player.cooldown > 0)
    {
        return false;
    }
    if (const auto locked = LockedTarget())
    {
        if (Distance(player.position, locked->position) > range ||
            !clearShot(player.position, locked->position))
        {
            return false;
        }
        // Resolve only the current incarnation; death revives in-place and clears the lock.
        auto& target = people[static_cast<size_t>(locked - people.data())];
        Hit(player, target, damage);
        return true;
    }
    ClearLock();
    Person* target = nullptr;
    double nearest = range;
    for (auto& person : people)
    {
        if (person.job == Job::Player || !person.alive)
        {
            continue;
        }
        if (TownAt(person.position) >= 0 && person.selfDefense <= 0)
        {
            continue; // Initiating combat inside town requires PK plus an explicit lock-on.
        }
        const bool hostile = IsHostile(person);
        if (!hostile && person.selfDefense <= 0 && !(pk && person.id == selected))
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
    if (!LockedTarget())
    {
        ClearLock();
    }
    LogPlayer(pk ? L"PK 켜짐: 마을 안 선제공격은 좌클릭 락온 필요 · 공격받으면 자동 반격"
                 : L"PK 꺼짐: 마을 안 선제공격 금지 · 공격한 상대는 자동 반격·락온 가능");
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

const WorldSociety::Person* WorldSociety::FindPerson(std::uint64_t id) const
{
    const auto found = std::find_if(people.begin(), people.end(),
                                    [id](const Person& person)
                                    {
                                        return person.id == id;
                                    });
    return found == people.end() ? nullptr : &*found;
}

WorldSociety::TradeQuote WorldSociety::InspectMerchant(std::uint64_t merchant) const
{
    TradeQuote quote;
    const auto trader = FindPerson(merchant);
    if (!trader || !trader->alive || trader->job != Job::Merchant || !Player().alive)
    {
        quote.reason = L"거래 가능한 상인이 없습니다.";
        return quote;
    }
    quote.town = TownAt(trader->position);
    if (quote.town < 0 || TownAt(Player().position) != quote.town)
    {
        quote.reason = L"같은 마을 안에서 거래할 수 있습니다.";
        return quote;
    }
    if (Distance(trader->position, Player().position) > TradeRange)
    {
        quote.reason = L"상인에게 더 가까이 가야 합니다.";
        return quote;
    }
    quote.available = true;
    return quote;
}

WorldSociety::TradeQuote WorldSociety::InspectTrade(std::uint64_t merchant, bool buyParts) const
{
    auto quote = InspectMerchant(merchant);
    if (!quote.available)
    {
        return quote;
    }
    quote.available = false;
    const auto& town = towns[quote.town];
    const auto& player = Player();
    const auto price = static_cast<long long>(town.price) + (buyParts ? 1 : 0);
    const int limit = (std::numeric_limits<int>::max)();
    if (price <= 0 || price > limit)
    {
        quote.reason = L"거래 가격을 확인할 수 없습니다.";
        return quote;
    }
    quote.price = static_cast<int>(price);
    if (buyParts && town.stock <= 0)
    {
        quote.reason = L"시장 부품 재고가 없습니다.";
    }
    else if (buyParts && player.gold < quote.price)
    {
        quote.reason = L"크레딧이 부족합니다.";
    }
    else if (!buyParts && player.cargo <= 0)
    {
        quote.reason = L"판매할 부품이 없습니다.";
    }
    else if (!buyParts && town.gold < quote.price)
    {
        quote.reason = L"시장의 크레딧이 부족합니다.";
    }
    else if ((buyParts && (player.cargo == limit || town.gold > limit - quote.price)) ||
             (!buyParts && (town.stock == limit || player.gold > limit - quote.price)))
    {
        quote.reason = L"보유 수량 한도에 도달했습니다.";
    }
    else
    {
        quote.available = true;
        quote.reason = L"거래할 수 있습니다.";
    }
    return quote;
}

bool WorldSociety::Trade(std::uint64_t merchant, bool buyParts)
{
    const auto quote = InspectTrade(merchant, buyParts);
    if (!quote.available)
    {
        return false;
    }
    auto& player = Player();
    auto& town = towns[quote.town];
    if (buyParts)
    {
        player.gold -= quote.price;
        town.gold += quote.price;
        ++player.cargo;
        --town.stock;
    }
    else
    {
        player.gold += quote.price;
        town.gold -= quote.price;
        --player.cargo;
        ++town.stock;
    }
    ++trades;
    Log(FindPerson(merchant)->name + (buyParts ? L": 부품 1개 구매 · " : L": 부품 1개 판매 · ") +
        std::to_wstring(quote.price) + L" Cr");
    return true;
}

void WorldSociety::HoldTrader(std::uint64_t merchant)
{
    tradingTarget = merchant;
}

WorldSociety::GrowthQuote WorldSociety::InspectGrowth(std::uint64_t merchant, GrowthOffer offer, int level,
                                                      int speed) const
{
    GrowthQuote quote;
    quote.trade = InspectMerchant(merchant);
    if (!quote.trade.available)
    {
        return quote;
    }
    quote.trade.available = false;
    if (offer == GrowthOffer::Experience)
    {
        quote.experience = 12;
        quote.trade.price = 18;
        if (level >= 20)
        {
            quote.trade.reason = L"플레이어 최대 레벨입니다.";
            return quote;
        }
    }
    else
    {
        const bool damage = offer == GrowthOffer::Damage;
        const int current = damage ? Player().weapon : speed;
        if (current >= 3)
        {
            quote.trade.reason = L"현재 강화 단계 +" + std::to_wstring(current) + L" · 추가 강화 한도 +3";
            return quote;
        }
        constexpr int levels[] = {2, 3, 5};
        quote.stage = current + 1;
        quote.level = levels[current];
        quote.trade.price = 20 + 15 * current;
        quote.quantity = quote.stage;
        quote.material =
            damage ? (current == 2 ? MonsterKind::Armored : MonsterKind::Legged) : MonsterKind::Winged;
        const int kind = static_cast<int>(quote.material);
        quote.sourceTown = 0;
        for (int town = 1; town < static_cast<int>(towns.size()); ++town)
        {
            if (MonsterWeights[town][kind] > MonsterWeights[quote.sourceTown][kind])
            {
                quote.sourceTown = town;
            }
        }
        if (level < quote.level || MaterialCount(quote.material) < quote.quantity)
        {
            quote.trade.reason =
                level < quote.level ? L"플레이어 레벨이 부족합니다." : L"강화 재료가 부족합니다.";
            return quote;
        }
    }
    if (Player().gold < quote.trade.price)
    {
        quote.trade.reason = L"크레딧이 부족합니다.";
    }
    else if (towns[quote.trade.town].gold > (std::numeric_limits<int>::max)() - quote.trade.price)
    {
        quote.trade.reason = L"시장의 크레딧 보유 한도에 도달했습니다.";
    }
    else
    {
        quote.trade.available = true;
        quote.trade.reason = L"거래할 수 있습니다.";
    }
    return quote;
}

WorldSociety::GrowthQuote WorldSociety::BuyGrowth(std::uint64_t merchant, GrowthOffer offer, int level,
                                                  int& speed)
{
    const auto quote = InspectGrowth(merchant, offer, level, speed);
    if (!quote.trade.available)
    {
        return quote;
    }
    Player().gold -= quote.trade.price;
    towns[quote.trade.town].gold += quote.trade.price;
    materials[static_cast<int>(quote.material)] -= quote.quantity;
    if (offer == GrowthOffer::Damage)
    {
        Player().weapon = quote.stage;
    }
    else if (offer == GrowthOffer::Speed)
    {
        speed = quote.stage;
    }
    ++trades;
    return quote;
}

const wchar_t* WorldSociety::MonsterName(MonsterKind kind)
{
    static const wchar_t* names[] = {L"날개형 드론", L"다리형 드론", L"장갑형 드론"};
    return names[static_cast<int>(kind)];
}

const wchar_t* WorldSociety::MaterialName(MonsterKind kind)
{
    static const wchar_t* names[] = {L"회전 모터", L"구동 관절", L"출력 코어"};
    return names[static_cast<int>(kind)];
}

int WorldSociety::MaterialCount(MonsterKind kind) const
{
    return materials[static_cast<int>(kind)];
}

WorldSociety::TradeQuote WorldSociety::InspectMaterialExchange(std::uint64_t merchant, MonsterKind give,
                                                               MonsterKind receive) const
{
    auto quote = InspectMerchant(merchant);
    if (!quote.available)
    {
        return quote;
    }
    quote.available = false;
    if (give == receive)
    {
        quote.reason = L"서로 다른 종류의 부품을 선택하세요.";
    }
    else if (MaterialCount(give) < MaterialExchangeCost)
    {
        quote.reason = L"내줄 부품이 3개 필요합니다.";
    }
    else if (MaterialCount(receive) == (std::numeric_limits<int>::max)())
    {
        quote.reason = L"받을 부품의 보유 한도에 도달했습니다.";
    }
    else
    {
        quote.available = true;
        quote.reason = L"교환할 수 있습니다.";
    }
    return quote;
}

WorldSociety::TradeQuote WorldSociety::ExchangeMaterials(std::uint64_t merchant, MonsterKind give,
                                                         MonsterKind receive)
{
    const auto quote = InspectMaterialExchange(merchant, give, receive);
    if (quote.available)
    {
        materials[static_cast<int>(give)] -= MaterialExchangeCost;
        ++materials[static_cast<int>(receive)];
        ++trades;
    }
    return quote;
}

const std::deque<WorldSociety::MaterialDrop>& WorldSociety::MaterialDrops() const
{
    return materialDrops;
}

const WorldSociety::MaterialDrop* WorldSociety::FindMaterial(std::uint64_t id) const
{
    const auto found = std::find_if(materialDrops.begin(), materialDrops.end(),
                                    [id](const MaterialDrop& drop)
                                    {
                                        return drop.id == id;
                                    });
    return found != materialDrops.end() ? &*found : nullptr;
}

bool WorldSociety::CollectMaterial(std::uint64_t id, Position origin)
{
    const auto found = std::find_if(materialDrops.begin(), materialDrops.end(),
                                    [id](const MaterialDrop& drop)
                                    {
                                        return drop.id == id;
                                    });
    if (!Player().alive || found == materialDrops.end() || Distance(origin, found->position) > MaterialRange)
    {
        return false;
    }
    auto& count = materials[static_cast<int>(found->kind)];
    if (count > (std::numeric_limits<int>::max)() - found->quantity)
    {
        return false;
    }
    count += found->quantity;
    materialDrops.erase(found);
    return true;
}

int WorldSociety::TakeHuntExperience()
{
    const int earned = huntExperience;
    huntExperience = 0;
    return earned;
}

void WorldSociety::HoldConversation(std::uint64_t person)
{
    conversationTarget = person;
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
        LogPlayer(L"거래는 마을의 청록색 거점 주변에서 가능합니다.");
        return;
    }
    auto& town = towns[index];
    if (action == 'e')
    {
        if (!Sell(player, town))
        {
            LogPlayer(L"판매할 부품이 없거나 시장의 자금이 부족합니다.");
        }
    }
    else if (action == 't')
    {
        if (player.health >= player.maxHealth)
        {
            LogPlayer(L"이미 체력이 가득합니다.");
        }
        else if (player.gold >= 10)
        {
            player.gold -= 10;
            town.gold += 10;
            player.health = player.maxHealth;
            LogPlayer(L"정비소 치료 완료: 10 크레딧.");
        }
        else
        {
            LogPlayer(L"치료 비용 10 크레딧이 필요합니다. 마을에서 기다리면 천천히 회복합니다.");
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
    const wchar_t* names[] = {L"사냥꾼", L"상인", L"약탈자", L"구도자", L"고장 드론", L"현장 요원", L"전령"};
    return names[static_cast<int>(job)];
}

const wchar_t* WorldSociety::ActivityName(Activity activity)
{
    const wchar_t* names[] = {L"이동", L"사냥",      L"약탈",      L"거래",        L"귀환·회복", L"성찰",
                              L"사망", L"귀가·거주", L"편지 배달", L"우체국 귀환", L"이사"};
    return names[static_cast<int>(activity)];
}
