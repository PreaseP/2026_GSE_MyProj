#include "stdafx.h"
#include "HudActor.h"
#include "PrototypeWorld.h"
#include "KoreanText.h"
#include <algorithm>
#include <sstream>
#include <iomanip>
#include <cmath>

void HudActor::OnDraw(RenderContext& context) const
{
    if (!context.text)
    {
        return;
    }
    const auto& world = context.world;
    const auto& society = world.Society();
    const auto& player = society.Player();
    auto& renderer = context.renderer;
    const Color white(.85f, .91f, .97f), cyan(.3f, .95f, 1), gold(1, .8f, .3f);
    const auto Text = [&](int x, int y, const std::wstring& value, Color color)
    {
        if (y > 0 && y < renderer.Height())
        {
            context.text->Draw(x, y, renderer.Height(), value, color);
        }
    };
    const auto door = context.paused ? Interior::Area::Outside : world.DoorInReach();
    std::wstring cityClock;
    if (world.Quests().EndingComplete())
    {
        const int minute = static_cast<int>(world.CityMinute());
        const auto period = minute < 300 || minute >= 1200 ? L"밤"
                            : minute < 480                 ? L"새벽"
                            : minute < 1020                ? L"낮"
                                                           : L"저녁";
        std::wostringstream clock;
        clock << L" · " << std::setfill(L'0') << std::setw(2) << minute / 60 << L":" << std::setw(2)
              << minute % 60 << L" " << period;
        cityClock = clock.str();
    }
    if (world.Indoors())
    {
        Text(20, 28,
             (world.CurrentArea() == Interior::Area::Facility     ? L"프로젝트 중앙 시설"
              : world.CurrentArea() == Interior::Area::Hospital   ? L"새벽 정비촌 병원"
              : world.CurrentArea() == Interior::Area::Passage    ? L"경계 연구촌 / 정비 통로"
              : world.CurrentArea() == Interior::Area::Inspection ? L"경계 연구촌 / 폐쇄된 점검 구역"
                                                                  : L"새벽 정비촌 / 집 겸 사무실") +
                 cityClock,
             cyan);
        Text(20, 52, world.Level().Status(), white);
        if (world.DebugHud())
        {
            Text(20, 76,
                 L"세계 시간 " + std::to_wstring(static_cast<int>(society.Time())) + L"초 · 거래 " +
                     std::to_wstring(society.Trades()) + L"회 · 편지 배달 " +
                     std::to_wstring(society.DeliveredLetters()) + L"건" +
                     (context.paused ? L" [일시정지]" : L""),
                 white);
        }
        if (!context.paused)
        {
            Text(20, renderer.Height() - 58,
                 door == Interior::Area::Outside    ? L"청록색 출구로 이동"
                 : door != world.CurrentArea()      ? L"[E] 중앙 시설 입장"
                 : door == Interior::Area::Facility ? L"[E] 정비 통로로 돌아가기"
                                                    : L"[E] 바깥으로 나가기",
                 cyan);
            Text(20, renderer.Height() - 36, L"WASD 이동 · Esc/Tab 메뉴", white);
        }
        if (world.MayorFightActive())
        {
            Text(20, 102,
                 L"시장 HP " +
                     std::to_wstring(static_cast<int>(std::ceil(world.Quests().Data().mayorHealth))) + L"/" +
                     std::to_wstring(static_cast<int>(QuestJournal::MayorMaxHealth)) +
                     (world.MayorLocked() ? L" · X 락온 해제" : L" · 좌클릭 락온"),
                 gold);
            Text(20, 126,
                 L"내 HP " + std::to_wstring(static_cast<int>(std::ceil(player.health))) + L"/" +
                     std::to_wstring(static_cast<int>(player.maxHealth)),
                 white);
            const float exposure = world.MayorExposure();
            Text(20, 150,
                 exposure > 0
                     ? L"보호막 해제 · 받는 피해 ×1.5 · " +
                           std::to_wstring(static_cast<int>(std::ceil(exposure))) + L"초"
                     : L"보호막 가동 · 중계기 차단 " + std::to_wstring(world.DisabledMayorRelays()) + L"/2",
                 exposure > 0 ? gold : cyan);
            Text(20, 174, world.MayorAttackWarning(), gold);
        }
        return;
    }
    if (door != Interior::Area::Outside)
    {
        Text((std::max)(20, renderer.Width() / 2 - 105), renderer.Height() - 104,
             door == Interior::Area::Hospital     ? L"[E] 병원 입장"
             : door == Interior::Area::Passage    ? L"[E] 정비 통로 입장"
             : door == Interior::Area::Inspection ? L"[E] 점검 구역 입장"
                                                  : L"[E] 집 겸 사무실 입장",
             cyan);
    }
    else if (!context.paused && context.help)
    {
        const auto door = Interior::Workshop().entrance;
        const double x = door.x - world.CameraX(), y = door.y - world.CameraY();
        const int sx = static_cast<int>(renderer.Width() * .5 + (x - y) * world.Scale());
        const int sy = static_cast<int>(renderer.Height() * .5 + (.5 * (x + y) - 18) * world.Scale());
        if (sx >= 65 && sx < renderer.Width() - 65 && sy >= 215 && sy < renderer.Height() - 78)
        {
            Text(sx - 54, sy, L"집 겸 사무실", cyan);
        }
    }
    const int town = society.TownAt(player.position);
    const int region = town >= 0 ? town : society.NearestTown(player.position);
    const std::wstring location = region < 0 ? L"위험 구역" :
        society.Towns()[region].name + (town >= 0 ? L"  ·  안전 구역" : L" 외곽  ·  위험 구역");
    Text(20, 28, location + cityClock, town >= 0 ? cyan : Color(1, .36f, .12f));
    Text(20, 52, world.Level().Status(), white);
    Text(20, 76,
         L"자산 " + std::to_wstring(player.gold) + L" Cr · 부품 " + std::to_wstring(player.cargo) +
             L" · 처치 " + std::to_wstring(player.kills) + L" · PK " +
             (society.PK() ? L"켜짐: 선택 인물 공격" : L"꺼짐: 적대 대상만 공격"),
         gold);
    if (world.DebugHud())
    {
        size_t npcCount = 0, monsterCount = 0;
        for (const auto& person : society.People())
        {
            if (!person.alive)
            {
                continue;
            }
            if (person.job == WorldSociety::Job::Machine)
            {
                ++monsterCount;
            }
            else if (person.job != WorldSociety::Job::Player)
            {
                ++npcCount;
            }
        }
        Text(20, 100,
             L"NPC " + std::to_wstring(npcCount) + L"명 / 몹 " + std::to_wstring(monsterCount) +
                 L"기 · 마을 " + std::to_wstring(society.Towns().size()) + L"곳 · 거래 " +
                 std::to_wstring(society.Trades()) + L"회 · 즉시 부활 " +
                 std::to_wstring(society.Respawns()) + L"회 · 세계 시간 " +
                 std::to_wstring(static_cast<int>(society.Time())) + L"초" +
                 (context.paused ? L" [일시정지]" : L""),
             white);
        if (town >= 0)
        {
            const auto& market = society.Towns()[town];
            Text(20, 124,
                 market.name + L" · 부품 매입 " + std::to_wstring(market.price) + L" Cr · 재고 " +
                     std::to_wstring(market.stock) + L" · 시장 자금 " + std::to_wstring(market.gold),
                 cyan);
        }
        else
        {
            Text(20, 124, L"마을 밖 위험 구역 · 고장 드론과 약탈자 경계 · 인접 거점 중심까지 도보 약 21.5초",
                 gold);
        }
        if (const auto* person = society.Selected())
        {
            Text(20, 151,
                 L"관찰 " + person->name + L" #" + std::to_wstring(person->id) + L" " +
                     WorldSociety::JobName(person->job) + L" / " +
                     WorldSociety::ActivityName(person->activity) + L" · HP " +
                     std::to_wstring(static_cast<int>(person->health)) + L"/" +
                     std::to_wstring(static_cast<int>(person->maxHealth)) + L" · 자산 " +
                     std::to_wstring(person->gold) + L" · 부품 " + std::to_wstring(person->cargo) +
                     L" · 깨달음 " + std::to_wstring(person->insight),
                 white);
            std::wostringstream weights;
            weights << std::fixed << std::setprecision(2) << L"목표 가중치: 자산 " << person->greed
                    << L" / 약탈 " << person->violence << L" / 깨달음 " << person->wisdom << L" · 거점 "
                    << society.Towns()[person->home].name << L" · 거리 "
                    << static_cast<int>(WorldSociety::Distance(player.position, person->position))
                    << L" · 집 " << (person->house >= 0 ? L"#" + std::to_wstring(person->house + 1) : L"없음")
                    << L" · 소식 " << person->news.size() << L"곳";
            if (person->migrationTarget >= 0)
            {
                weights << L" → " << society.Towns()[person->migrationTarget].name;
            }
            Text(20, 175, weights.str(), gold);
        }
        else
        {
            Text(20, 151, L"N: 인물 순환 관찰 · 초록 사냥꾼 / 금색 상인 / 빨강 약탈자 / 보라 구도자", white);
        }
        Text(20, 202,
             L"편지 배달 " + std::to_wstring(society.DeliveredLetters()) + L"건 · 이사 완료 " +
                 std::to_wstring(society.Migrations()) +
                 L"건 · 초기 주민 30명/마을 · 주거 구역 1,536 × 1,536",
             cyan);
    }
    if (!world.DebugHud())
    {
        if (const auto* notice = society.PlayerNotice())
        {
            Text(20, 100, *notice, cyan);
        }
    }
    if (!context.help)
    {
        return;
    }
    for (const auto& market : society.Towns())
    {
        const double x = market.position.x - world.CameraX();
        const double y = market.position.y - world.CameraY();
        const int sx = static_cast<int>(renderer.Width() * .5 + (x - y) * world.Scale());
        const int sy = static_cast<int>(renderer.Height() * .5 + (.5 * (x + y) - 55) * world.Scale());
        if (sx >= 90 && sx < renderer.Width() - 90 && sy > 215 && sy < renderer.Height() - 190)
        {
            Text(sx - 55, sy, market.name, cyan);
        }
    }
    if (!world.DebugHud())
    {
        Text(20, renderer.Height() - 42,
             L"WASD 이동 · Space 달리기 · E 출입/판매 · T 치료 · Y 상점 · Esc 메뉴", white);
        Text(20, renderer.Height() - 18,
             L"우클릭 상호작용 · 적 좌클릭 락온 · X 해제 · Q 사거리 · K PK · H 안내", cyan);
        return;
    }
    if (const auto* person = society.Selected())
    {
        if (person->house >= 0)
        {
            const auto& house = society.Houses()[person->house];
            const double x = house.position.x + 45 - world.CameraX();
            const double y = house.position.y + 42 - world.CameraY();
            const int sx = static_cast<int>(renderer.Width() * .5 + (x - y) * world.Scale());
            const int sy = static_cast<int>(renderer.Height() * .5 +
                                            (.5 * (x + y) - 145 - house.id % 4 * 7) * world.Scale());
            if (sx > 80 && sx < renderer.Width() - 160 && sy > 215 && sy < renderer.Height() - 190)
            {
                Text(sx - 65, sy, person->name + L" 집 #" + std::to_wstring(house.id + 1), gold);
            }
        }
    }
    int row = 228;
    for (const auto& market : society.Towns())
    {
        Text(20, row,
             market.name + L" [" + std::to_wstring(static_cast<int>(market.position.x)) + L", " +
                 std::to_wstring(static_cast<int>(market.position.y)) + L"] · 거리 " +
                 std::to_wstring(static_cast<int>(WorldSociety::Distance(player.position, market.position))),
             cyan);
        row += 22;
    }
    Text(20, row,
         L"내 위치 [" + std::to_wstring(static_cast<int>(player.position.x)) + L", " +
             std::to_wstring(static_cast<int>(player.position.y)) + L"] · 사냥터: 각 마을에서 월드 X +1152",
         white);
    if (renderer.Height() >= 640)
    {
        row = renderer.Height() - 170;
        for (const auto& event : society.Events())
        {
            Text(20, row, event, Color(.7f, .8f, .85f));
            row += 22;
        }
    }
    Text(20, renderer.Height() - 66,
         L"WASD 이동 · Space 달리기 · 휠 확대 · E 출입/판매 · T 치료(10 Cr) · Y 상인 강화 메뉴", white);
    Text(20, renderer.Height() - 42,
         L"NPC 우클릭 대화/거래 · WASD 접근 취소 · N 인물 관찰 · K PK · Esc/Tab 메뉴 · R 초기화 · H 안내",
         white);
    Text(20, renderer.Height() - 18,
         L"적 좌클릭 락온 · X 해제 · Q 사거리 · C 청크 · P 후처리 · B 블룸 · V 비넷 · F 흐림 · [ / ] 노출",
         cyan);
}
