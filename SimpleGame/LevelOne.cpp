#include "stdafx.h"
#include "LevelOne.h"
#include "PrototypeWorld.h"
#include "PlayerActor.h"
#include "EnemyActor.h"
#include "PickupActor.h"
#include <algorithm>
#include <cmath>
#include <sstream>

namespace
{
    void Drop(PrototypeWorld& world, Point position, DropType type)
    {
        world.Scene().Spawn<PickupActor>(world.CombatRoot(),
                                         world.Scene().ToLocal(world.CombatRoot(), position), type);
    }
} // namespace

void LevelOne::Reset(unsigned int seed, PrototypeWorld& world)
{
    owner = &world;
    random.seed(seed);
    kills = souls = upgrades = heals = magnets = 0;
    spawnTimer = 2;
    complete = false;
    SetNotice(L"레벨 1: 가까운 영혼석으로 이동하세요. 사거리 안의 적은 자동으로 공격합니다.");
    Drop(world, {122, 32, 0}, DropType::Soul);
}

const PlayerStats& LevelOne::Stats() const
{
    static const PlayerStats fallback;
    const auto player = owner ? owner->Player() : nullptr;
    return player ? player->Stats() : fallback;
}

bool LevelOne::IsDown() const
{
    return !owner || !owner->Player() || Stats().IsDown();
}

void LevelOne::SetNotice(const std::wstring& message)
{
    notice = message;
    noticeTimer = 6;
}

void LevelOne::Update(float dt, PrototypeWorld& world)
{
    noticeTimer = (std::max)(0.0f, noticeTimer - dt);
    for (const auto& event : world.TakeEvents())
    {
        switch (event.type)
        {
            case GameEventType::EnemyKilled:
            {
                ++kills;
                if (auto player = world.Player())
                {
                    if (player->Stats().AddExperience(3))
                    {
                        SetNotice(L"성장! 공격력·최대 체력·사거리·수집 범위 증가, 발사 대기 시간 감소.");
                    }
                }
                Drop(world, event.position, DropType::Soul);
                Drop(world, event.position,
                     kills % 3 == 1 ? DropType::Upgrade
                                    : (kills % 3 == 2 ? DropType::Heal : DropType::Magnet));
                break;
            }
            case GameEventType::ItemCollected:
                switch (event.item)
                {
                    case DropType::Soul:
                        ++souls;
                        break;
                    case DropType::Upgrade:
                        ++upgrades;
                        SetNotice(
                            L"강화 부품 수집! 무기 강화 단계와 발사체 공격력이 증가합니다. (최대 8단계)");
                        break;
                    case DropType::Heal:
                        ++heals;
                        SetNotice(L"회복 키트 수집! 체력을 최대 35 회복합니다.");
                        break;
                    case DropType::Magnet:
                        ++magnets;
                        SetNotice(L"자석 활성화! 8초 동안 주변 320 범위의 아이템을 끌어옵니다.");
                        break;
                }
                break;
            case GameEventType::PlayerHit:
                SetNotice(L"피격! 거리를 벌리고 회복 키트를 수집하세요.");
                break;
            case GameEventType::PlayerLeveledUp:
                SetNotice(L"성장! 공격력·최대 체력·사거리·수집 범위 증가, 발사 대기 시간 감소.");
                break;
        }
    }
    if (dt <= 0 || IsDown())
    {
        return;
    }
    spawnTimer -= dt;
    if (spawnTimer <= 0)
    {
        Point position;
        if (world.Scene().Query<EnemyActor>().size() < 12 &&
            world.Navigation().SampleSpawn(random, world, position))
        {
            world.Scene().Spawn<EnemyActor>(world.CombatRoot(),
                                            world.Scene().ToLocal(world.CombatRoot(), position),
                                            static_cast<int>(random() % 3));
        }
        spawnTimer = 1.8f;
    }
    if (!complete && kills >= 12 && Stats().level >= 3 && souls >= 5 && upgrades > 0 && heals > 0 &&
        magnets > 0)
    {
        complete = true;
        SetNotice(L"레벨 1 완료! 파밍 훈련을 마쳤습니다. 계속 탐험하거나 R로 새 지형에서 재도전하세요.");
    }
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
    text << L"목표: 처치 " << (std::min)(12, kills) << L"/12 · 성장 " << (std::min)(3, Stats().level)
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

    if (Stats().magnetTimer > 0)
    {
        text << L" · 자석 " << static_cast<int>(std::ceil(Stats().magnetTimer)) << L"초 남음";
    }

    return text.str();
}
