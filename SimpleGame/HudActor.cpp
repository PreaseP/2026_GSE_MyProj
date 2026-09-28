#include "stdafx.h"
#include "HudActor.h"
#include "PrototypeWorld.h"
#include "KoreanText.h"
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
    Text(20, 28, L"전승의 도시 / 살아가는 오픈월드", cyan);
    Text(20, 52, world.Level().Status(), white);
    Text(20, 76,
         L"자산 " + std::to_wstring(player.gold) + L" Cr · 부품 " + std::to_wstring(player.cargo) +
             L" · 처치 " + std::to_wstring(player.kills) + L" · PK " +
             (society.PK() ? L"켜짐: 선택 인물 공격" : L"꺼짐: 적대 대상만 공격"),
         gold);
    Text(20, 100,
         L"NPC 18명 / 몹 15기 · 거래 " + std::to_wstring(society.Trades()) + L"회 · 즉시 부활 " +
             std::to_wstring(society.Respawns()) + L"회 · 세계 시간 " +
             std::to_wstring(static_cast<int>(society.Time())) + L"초" +
             (context.paused ? L" [일시정지]" : L""),
         white);
    const int town = society.TownAt(player.position);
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
        Text(20, 124, L"위험 구역 · 고장 드론과 약탈자를 경계하세요. 청록색 고리는 마을입니다.", gold);
    }
    if (const auto* person = society.Selected())
    {
        Text(20, 151,
             L"관찰 #" + std::to_wstring(person->id) + L" " + WorldSociety::JobName(person->job) + L" / " +
                 WorldSociety::ActivityName(person->activity) + L" · HP " +
                 std::to_wstring(static_cast<int>(person->health)) + L"/" +
                 std::to_wstring(static_cast<int>(person->maxHealth)) + L" · 자산 " +
                 std::to_wstring(person->gold) + L" · 부품 " + std::to_wstring(person->cargo) +
                 L" · 깨달음 " + std::to_wstring(person->insight),
             white);
        std::wostringstream weights;
        weights << std::fixed << std::setprecision(2) << L"목표 가중치: 자산 " << person->greed << L" / 약탈 "
                << person->violence << L" / 깨달음 " << person->wisdom << L" · 거점 "
                << society.Towns()[person->home].name << L" · 거리 "
                << static_cast<int>(WorldSociety::Distance(player.position, person->position));
        Text(20, 175, weights.str(), gold);
    }
    else
    {
        Text(20, 151, L"N: 인물 순환 관찰 · 초록 사냥꾼 / 금색 상인 / 빨강 약탈자 / 보라 구도자", white);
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
    int row = 202;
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
             std::to_wstring(static_cast<int>(player.position.y)) + L"] · 사냥터: 각 마을에서 월드 X +240",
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
         L"WASD 이동 · Space 달리기 · 휠 확대 · E 판매 · T 치료(10 Cr) · Y 드론 강화", white);
    Text(20, renderer.Height() - 42,
         L"N 인물 선택 · K PK 전환 · Tab 일시정지 · R 월드 초기화 · H 안내 · Esc 종료", white);
    Text(20, renderer.Height() - 18,
         L"드론 자동 공격 · Q 사거리 · C 청크 · P 후처리 · B 블룸 · V 비넷 · F 흐림 · [ / ] 노출", cyan);
}
