#include "stdafx.h"
#include "LevelOne.h"
#include "PrototypeWorld.h"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <queue>
#include <sstream>

namespace
{
    double Distance(double x, double y, double tx, double ty)
    {
        const double dx = tx - x, dy = ty - y;
        return std::sqrt(dx * dx + dy * dy);
    }
} // namespace

void LevelOne::Reset(unsigned int seed)
{
    random.seed(seed);
    enemies.clear();
    projectiles.clear();
    drops.clear();
    navigation.distance.clear();
    level = 1;
    experience = weapon = kills = souls = upgrades = heals = magnets = 0;
    health = 100;
    shotTimer = navTimer = invulnerability = magnetTimer = time = 0;
    spawnTimer = 2.0f;
    complete = false;
    SetNotice(L"레벨 1: 가까운 영혼석으로 이동하세요. 사거리 안의 적은 자동으로 공격합니다.");
    drops.push_back({122, 32, DropType::Soul, 0, false});
}

bool LevelOne::IsDown() const
{
    return health <= 0;
}

bool LevelOne::IsComplete() const
{
    return complete;
}

float LevelOne::Health() const
{
    return health;
}

float LevelOne::MaxHealth() const
{
    return 100.0f + (level - 1) * 12.0f;
}

float LevelOne::Damage() const
{
    return 14.0f + (level - 1) * 3.0f + weapon * 5.0f;
}

float LevelOne::Cooldown() const
{
    return (std::max)(.20f, .8f / (1 + (level - 1) * .14f));
}

float LevelOne::Range() const
{
    return (std::min)(300.0f, 220.0f + (level - 1) * 6.0f);
}

float LevelOne::PickupRange() const
{
    return magnetTimer > 0 ? 320.0f : (std::min)(80.0f, 44.0f + (level - 1) * 3.0f);
}

int LevelOne::ExperienceRequired() const
{
    return 18 + (level - 1) * 12;
}

void LevelOne::ToggleRange()
{
    showRange = !showRange;
}

void LevelOne::SetNotice(const std::wstring& message)
{
    notice = message;
    noticeTimer = 6;
}

void LevelOne::AddExperience(int amount)
{
    if (level >= 20)
    {
        return;
    }

    experience += amount;

    while (level < 20 && experience >= ExperienceRequired())
    {
        experience -= ExperienceRequired();
        ++level;
        health = (std::min)(MaxHealth(), health + 24.0f);
        shotTimer = (std::min)(shotTimer, Cooldown());
        SetNotice(L"성장! 공격력·최대 체력·사거리·수집 범위 증가, 발사 대기 시간 감소.");
    }

    if (level == 20)
    {
        experience = 0;
    }
}

void LevelOne::RebuildNavigation(const PrototypeWorld& world)
{
    navigation.x = world.PlayerX();
    navigation.y = world.PlayerY();
    // A player can stand closer to a wall than the larger enemy navigation radius.
    // Anchor the field on an adjacent reachable point in that case.
    if (!world.IsWalkable(navigation.x, navigation.y, 10))
    {
        bool found = false;

        for (int y = -1; y <= 1 && !found; ++y)
        {
            for (int x = -1; x <= 1 && !found; ++x)
            {
                const double nx = world.PlayerX() + x * 12, ny = world.PlayerY() + y * 12;

                if (world.IsWalkable(nx, ny, 10) &&
                    world.CanTravel(world.PlayerX(), world.PlayerY(), nx, ny, 8))
                {
                    navigation.x = nx;
                    navigation.y = ny;
                    found = true;
                }
            }
        }
    }
    navigation.distance.assign(Navigation::Side * Navigation::Side, -1);
    const int center = Navigation::Center;
    const int start = center * Navigation::Side + center;
    navigation.distance[start] = 0;
    std::queue<int> frontier;
    frontier.push(start);
    const int offsets[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};

    while (!frontier.empty())
    {
        const int current = frontier.front();
        frontier.pop();
        const int x = current % Navigation::Side, y = current / Navigation::Side;
        const double wx = navigation.x + (x - center) * Navigation::Step;
        const double wy = navigation.y + (y - center) * Navigation::Step;

        for (const auto& offset : offsets)
        {
            const int nx = x + offset[0], ny = y + offset[1];

            if (nx < 0 || ny < 0 || nx >= Navigation::Side || ny >= Navigation::Side)
            {
                continue;
            }

            const int next = ny * Navigation::Side + nx;
            const double tx = navigation.x + (nx - center) * Navigation::Step;
            const double ty = navigation.y + (ny - center) * Navigation::Step;

            if (navigation.distance[next] < 0 && world.CanTravel(wx, wy, tx, ty, 10))
            {
                navigation.distance[next] = navigation.distance[current] + 1;
                frontier.push(next);
            }
        }
    }
}

void LevelOne::Spawn(const PrototypeWorld& world)
{
    // Only reachable navigation cells can spawn enemies; no enclosed lots or wall spawns.
    for (int attempt = 0; attempt < 80; ++attempt)
    {
        const int index = static_cast<int>(random() % navigation.distance.size());

        if (navigation.distance[index] < 0)
        {
            continue;
        }

        const double x = navigation.x + (index % Navigation::Side - Navigation::Center) * Navigation::Step;
        const double y = navigation.y + (index / Navigation::Side - Navigation::Center) * Navigation::Step;
        const double distance = Distance(x, y, world.PlayerX(), world.PlayerY());

        if (distance < 200 || distance > 310 || !world.IsWalkable(x, y, 10))
        {
            continue;
        }

        bool occupied = false;

        for (const auto& enemy : enemies)
        {
            if (Distance(x, y, enemy.x, enemy.y) < 35)
            {
                occupied = true;
                break;
            }
        }

        if (!occupied)
        {
            const int kind = static_cast<int>(random() % 3);
            const float hp = kind == 2 ? 44.0f : (kind == 1 ? 30.0f : 24.0f);
            enemies.push_back({x, y, hp, hp, 0, kind});
            return;
        }
    }
}

void LevelOne::MoveEnemies(float dt, PrototypeWorld& world)
{
    for (auto& enemy : enemies)
    {
        enemy.hitFlash = (std::max)(0.0f, enemy.hitFlash - dt);
        double tx = world.PlayerX(), ty = world.PlayerY();

        if (!world.CanTravel(enemy.x, enemy.y, tx, ty, 10))
        {
            const int gx = static_cast<int>(std::round((enemy.x - navigation.x) / Navigation::Step)) +
                           Navigation::Center;
            const int gy = static_cast<int>(std::round((enemy.y - navigation.y) / Navigation::Step)) +
                           Navigation::Center;
            double best = 1e9;
            tx = enemy.x;
            ty = enemy.y;

            for (int y = gy - 1; y <= gy + 1; ++y)
            {
                for (int x = gx - 1; x <= gx + 1; ++x)
                {
                    if (x < 0 || y < 0 || x >= Navigation::Side || y >= Navigation::Side)
                    {
                        continue;
                    }

                    const int cost = navigation.distance[y * Navigation::Side + x];
                    const double wx = navigation.x + (x - Navigation::Center) * Navigation::Step;
                    const double wy = navigation.y + (y - Navigation::Center) * Navigation::Step;
                    // Prefer a lower-cost cell even when its travel distance ties the
                    // current cell's score, otherwise enemies can stall on grid centers.
                    const double score = cost * Navigation::Step * 1.5 + Distance(enemy.x, enemy.y, wx, wy);

                    if (cost >= 0 && score < best && world.CanTravel(enemy.x, enemy.y, wx, wy, 10))
                    {
                        best = score;
                        tx = wx;
                        ty = wy;
                    }
                }
            }
        }

        const double distance = Distance(enemy.x, enemy.y, tx, ty);

        const double playerDistance = Distance(enemy.x, enemy.y, world.PlayerX(), world.PlayerY());

        if (distance > .1 && playerDistance > 16)
        {
            const double speed = enemy.kind == 0 ? 64 : (enemy.kind == 1 ? 52 : 39);
            const double step = (std::min)((std::min)(distance, playerDistance - 16), speed * dt);
            world.MoveActor(enemy.x, enemy.y, (tx - enemy.x) / distance * step,
                            (ty - enemy.y) / distance * step);
        }

        if (invulnerability <= 0 && Distance(enemy.x, enemy.y, world.PlayerX(), world.PlayerY()) < 19 &&
            world.CanTravel(enemy.x, enemy.y, world.PlayerX(), world.PlayerY(), 2))
        {
            health = (std::max)(0.0f, health - (enemy.kind == 2 ? 14.0f : 8.0f));
            invulnerability = .8f;
            SetNotice(L"피격! 거리를 벌리고 회복 키트를 수집하세요.");

            if (IsDown())
            {
                return;
            }
        }
    }
}

void LevelOne::Fire(float dt, const PrototypeWorld& world)
{
    shotTimer = (std::max)(0.0f, shotTimer - dt);

    if (shotTimer > 0)
    {
        return;
    }

    const Enemy* target = nullptr;
    double nearest = Range();

    for (const auto& enemy : enemies)
    {
        const double distance = Distance(world.PlayerX(), world.PlayerY(), enemy.x, enemy.y);

        if (enemy.health > 0 && distance <= nearest &&
            world.CanTravel(world.PlayerX(), world.PlayerY(), enemy.x, enemy.y, 2))
        {
            target = &enemy;
            nearest = distance;
        }
    }

    if (target)
    {
        // Even if the player walks directly over an enemy, auto-fire must keep working.
        const double dx = nearest > .001 ? (target->x - world.PlayerX()) / nearest : 1;
        const double dy = nearest > .001 ? (target->y - world.PlayerY()) / nearest : 0;
        projectiles.push_back({world.PlayerX(), world.PlayerY(), dx, dy, Range(), Damage()});
        shotTimer = Cooldown();
    }
}

void LevelOne::UpdateProjectiles(float dt, const PrototypeWorld& world)
{
    for (auto& projectile : projectiles)
    {
        double travel = (std::min)(static_cast<double>(projectile.remaining), 440.0 * dt);

        // Small swept steps prevent tunneling through either enemies or buildings.
        while (travel > 0 && projectile.remaining > 0)
        {
            const double step = (std::min)(4.0, travel);
            projectile.x += projectile.dx * step;
            projectile.y += projectile.dy * step;
            projectile.remaining -= static_cast<float>(step);
            travel -= step;

            if (!world.IsWalkable(projectile.x, projectile.y, 2))
            {
                projectile.remaining = 0;
                break;
            }

            for (auto& enemy : enemies)
            {
                if (enemy.health > 0 && Distance(projectile.x, projectile.y, enemy.x, enemy.y) < 12)
                {
                    enemy.health -= projectile.damage;
                    enemy.hitFlash = .15f;
                    projectile.remaining = 0;
                    break;
                }
            }
        }
    }

    projectiles.erase(std::remove_if(projectiles.begin(), projectiles.end(),
                                     [](const Projectile& p)
                                     {
                                         return p.remaining <= 0;
                                     }),
                      projectiles.end());

    for (const auto& enemy : enemies)
    {
        if (enemy.health <= 0)
        {
            ++kills;
            AddExperience(3);
            drops.push_back({enemy.x, enemy.y, DropType::Soul, 0, false});
            // Deterministic category cycle guarantees exposure to every tutorial item.
            const DropType reward =
                kills % 3 == 1 ? DropType::Upgrade : (kills % 3 == 2 ? DropType::Heal : DropType::Magnet);
            drops.push_back({enemy.x, enemy.y, reward, 0, false});
        }
    }

    enemies.erase(std::remove_if(enemies.begin(), enemies.end(),
                                 [&](const Enemy& enemy)
                                 {
                                     return enemy.health <= 0 || Distance(enemy.x, enemy.y, world.PlayerX(),
                                                                          world.PlayerY()) > 460;
                                 }),
                  enemies.end());
}

void LevelOne::UpdateDrops(float dt, const PrototypeWorld& world)
{
    for (auto& drop : drops)
    {
        drop.age += dt;
        const double distance = Distance(drop.x, drop.y, world.PlayerX(), world.PlayerY());
        drop.attracted = drop.attracted || distance <= PickupRange();

        if (!drop.attracted)
        {
            continue;
        }

        if (distance > 10)
        {
            // Collected salvage floats over obstacles once attraction is engaged.
            const double step = (std::min)(distance, (magnetTimer > 0 ? 420.0 : 240.0) * dt);
            drop.x += (world.PlayerX() - drop.x) / distance * step;
            drop.y += (world.PlayerY() - drop.y) / distance * step;
        }
        else
        {
            switch (drop.type)
            {
                case DropType::Soul:
                    ++souls;
                    AddExperience(8);
                    break;

                case DropType::Upgrade:
                    ++upgrades;
                    weapon = (std::min)(8, weapon + 1);
                    SetNotice(L"강화 부품 수집! 무기 강화 단계와 발사체 공격력이 증가합니다. (최대 8단계)");
                    break;

                case DropType::Heal:
                    ++heals;
                    health = (std::min)(MaxHealth(), health + 35.0f);
                    SetNotice(L"회복 키트 수집! 체력을 최대 35 회복합니다.");
                    break;

                case DropType::Magnet:
                    ++magnets;
                    magnetTimer = 8;
                    SetNotice(L"자석 활성화! 8초 동안 주변 320 범위의 아이템을 끌어옵니다.");
                    break;
            }

            drop.age = 100;
        }
    }

    drops.erase(std::remove_if(drops.begin(), drops.end(),
                               [&](const Drop& drop)
                               {
                                   return drop.age >= 90 ||
                                          Distance(drop.x, drop.y, world.PlayerX(), world.PlayerY()) > 700;
                               }),
                drops.end());
}

void LevelOne::Update(float dt, PrototypeWorld& world)
{
    if (dt <= 0 || IsDown())
    {
        return;
    }

    time += dt;
    invulnerability = (std::max)(0.0f, invulnerability - dt);
    magnetTimer = (std::max)(0.0f, magnetTimer - dt);
    noticeTimer = (std::max)(0.0f, noticeTimer - dt);
    navTimer -= dt;

    if (navTimer <= 0 || navigation.distance.empty())
    {
        RebuildNavigation(world);
        navTimer = .6f;
    }

    spawnTimer -= dt;

    if (spawnTimer <= 0)
    {
        if (enemies.size() < 12)
        {
            Spawn(world);
        }

        spawnTimer = 1.8f;
    }

    MoveEnemies(dt, world);

    if (IsDown())
    {
        return;
    }

    Fire(dt, world);
    UpdateProjectiles(dt, world);
    UpdateDrops(dt, world);

    if (!complete && kills >= 12 && level >= 3 && souls >= 5 && upgrades > 0 && heals > 0 && magnets > 0)
    {
        complete = true;
        SetNotice(L"레벨 1 완료! 파밍 훈련을 마쳤습니다. 계속 탐험하거나 R로 새 지형에서 재도전하세요.");
    }
}

std::wstring LevelOne::Status() const
{
    std::wostringstream text;
    text << L"성장 " << level << L"단계   체력 " << static_cast<int>(std::ceil(health)) << L"/"
         << static_cast<int>(MaxHealth()) << L"   경험치 " << experience << L"/" << ExperienceRequired()
         << L"   무기 +" << weapon << L"   공격력 " << static_cast<int>(Damage()) << L"   발사 간격 "
         << std::fixed << std::setprecision(2) << Cooldown() << L"초";
    return text.str();
}

std::wstring LevelOne::Objectives() const
{
    if (IsDown())
    {
        return L"훈련 중단: 체력이 소진되었습니다. R로 새 맵에서 다시 시작하세요.";
    }

    if (complete)
    {
        return L"레벨 1 완료 · 자유 파밍 중 | R: 새 훈련 시작";
    }

    std::wostringstream text;
    text << L"목표: 처치 " << (std::min)(12, kills) << L"/12 · 성장 " << (std::min)(3, level)
         << L"/3 · 영혼석 " << (std::min)(5, souls) << L"/5 · 강화 " << (upgrades > 0 ? L"완료" : L"미완료")
         << L" · 회복 " << (heals > 0 ? L"완료" : L"미완료") << L" · 자석 "
         << (magnets > 0 ? L"완료" : L"미완료");
    return text.str();
}

std::wstring LevelOne::Notice() const
{
    if (noticeTimer > 0)
    {
        return notice;
    }

    std::wostringstream text;
    text << L"자동 조준 사거리 " << static_cast<int>(Range()) << L" · 자동 수집 범위 "
         << static_cast<int>(PickupRange());

    if (magnetTimer > 0)
    {
        text << L" · 자석 " << static_cast<int>(std::ceil(magnetTimer)) << L"초 남음";
    }

    return text.str();
}

void LevelOne::DrawRing(Renderer& r, double x, double y, double radius, Color color) const
{
    for (int i = 0; i < 64; i += 2)
    {
        const double a = i * 6.283185307 / 64, b = (i + 1) * 6.283185307 / 64;
        r.Quad({x + std::cos(a) * radius, y + std::sin(a) * radius, .7},
               {x + std::cos(b) * radius, y + std::sin(b) * radius, .7},
               {x + std::cos(b) * (radius + 1.4), y + std::sin(b) * (radius + 1.4), .7},
               {x + std::cos(a) * (radius + 1.4), y + std::sin(a) * (radius + 1.4), .7}, color);
    }
}

void LevelOne::Draw(Renderer& r, const PrototypeWorld& world) const
{
    if (showRange)
    {
        DrawRing(r, world.PlayerX(), world.PlayerY(), Range(), Color(.17f, .48f, .58f));
        DrawRing(r, world.PlayerX(), world.PlayerY(), PickupRange(), Color(.36f, .65f, .35f));
    }

    if (invulnerability > 0 || IsDown())
    {
        DrawRing(r, world.PlayerX(), world.PlayerY(), 17, Color(.95f, .18f, .16f).Glow(1));
    }

    for (const auto& enemy : enemies)
    {
        const Color body =
            enemy.hitFlash > 0
                ? Color(1, 1, 1)
                : (enemy.kind == 0 ? Color(.75f, .23f, .25f)
                                   : (enemy.kind == 1 ? Color(.63f, .30f, .67f) : Color(.60f, .39f, .18f)));
        const Color eye = Color(1, .12f, .08f).Glow(1.5f);
        r.Box(enemy.x - 8, enemy.y - 8, 7, 16, 16, enemy.kind == 2 ? 22 : 12, body);

        if (enemy.kind == 0)
        {
            r.Box(enemy.x - 17, enemy.y - 3, 13, 34, 6, 3, body);
        }
        else if (enemy.kind == 1)
        {
            for (int side = -1; side <= 1; side += 2)
            {
                r.Box(enemy.x + side * 11 - 2, enemy.y - 10, 1, 4, 20, 8, body);
            }
        }
        else
        {
            r.Box(enemy.x - 12, enemy.y - 12, 2, 24, 24, 6, body * .6f);
        }

        r.Box(enemy.x - 4, enemy.y + 8, 14, 8, 1, 3, eye);
        r.Quad({enemy.x - 12, enemy.y, 38}, {enemy.x + 12, enemy.y, 38}, {enemy.x + 12, enemy.y, 41},
               {enemy.x - 12, enemy.y, 41}, Color(.15f, .08f, .12f));
        const double fill = 24 * (std::max)(0.0f, enemy.health) / enemy.maxHealth;
        r.Quad({enemy.x - 12, enemy.y + .1, 38}, {enemy.x - 12 + fill, enemy.y + .1, 38},
               {enemy.x - 12 + fill, enemy.y + .1, 41}, {enemy.x - 12, enemy.y + .1, 41},
               Color(.95f, .23f, .25f));
    }

    for (const auto& projectile : projectiles)
    {
        r.Box(projectile.x - 2, projectile.y - 2, 18, 4, 4, 4, Color(.25f, .9f, 1).Glow(2));
        r.Box(projectile.x - projectile.dx * 7 - 1, projectile.y - projectile.dy * 7 - 1, 19, 2, 2, 2,
              Color(.25f, .6f, .85f).Glow(.7f));
    }

    for (const auto& drop : drops)
    {
        const double z = 8 + std::sin(time * 3 + drop.x) * 2;
        const Color color =
            drop.type == DropType::Soul
                ? Color(.55f, .30f, 1)
                : (drop.type == DropType::Upgrade
                       ? Color(1, .68f, .17f)
                       : (drop.type == DropType::Heal ? Color(.25f, .95f, .45f) : Color(.25f, .70f, 1)));
        // Distinct silhouettes as well as colors for each pickup category.
        if (drop.type == DropType::Heal)
        {
            r.Box(drop.x - 6, drop.y - 2, z, 12, 4, 3, color.Glow(.5f));
            r.Box(drop.x - 2, drop.y - 6, z, 4, 12, 3, color.Glow(.5f));
        }
        else if (drop.type == DropType::Magnet)
        {
            r.Box(drop.x - 6, drop.y - 5, z, 3, 10, 4, color.Glow(1));
            r.Box(drop.x + 3, drop.y - 5, z, 3, 10, 4, color.Glow(1));
            r.Box(drop.x - 6, drop.y + 3, z, 12, 3, 4, color.Glow(1));
        }
        else
        {
            r.Box(drop.x - 4, drop.y - 4, z, 8, 8, drop.type == DropType::Soul ? 12 : 4, color.Glow(.8f));
        }
    }
}
