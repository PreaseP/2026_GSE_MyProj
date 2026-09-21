#include "stdafx.h"
#include "HudActor.h"
#include "PrototypeWorld.h"
#include "KoreanText.h"
#include <sstream>
#include <iomanip>

void HudActor::OnDraw(RenderContext& context) const
{
    if (!context.text)
    {
        return;
    }
    auto* renderer = &context.renderer;
    const auto& world = context.world;
    const bool help = context.help, paused = context.paused;
    const auto Text = [&](int x, int y, const std::wstring& text, Color color)
    {
        const auto origin = WorldPosition();
        context.text->Draw(x + static_cast<int>(origin.x), y + static_cast<int>(origin.y), renderer->Height(),
                           text, color);
    };
    Text(24, 30, L"전승의 도시 / 레벨 1 — 파밍 훈련", Color(.35f, .92f, .97f));
    Text(24, 54, world.Level().Status(), Color(.85f, .9f, .95f));
    Text(24, 80, world.Level().Objectives(), Color(.94f, .75f, .32f));
    Text(24, 106, paused ? L"일시정지 · Tab을 누르면 계속합니다." : world.Level().Notice(),
         Color(.55f, .9f, .72f));
    Text(24, 132, L"보라 기둥: 영혼석 · 금색 부품: 강화 · 초록 십자: 회복 · 파란 자석: 광역 수집",
         Color(.72f, .78f, .88f));
    std::wostringstream status;
    status << L"현재 구역 [" << world.ChunkX() << L", " << world.ChunkY() << L"]   활성 청크 "
           << world.ActiveChunks() << L"개   확대 " << std::fixed << std::setprecision(2) << world.Scale()
           << L"배";
    std::wostringstream effects;

    if (renderer->PostProcessingActive())
    {
        effects << L"후처리 켜짐   빛 번짐 " << (renderer->BloomEnabled() ? L"켜짐" : L"꺼짐") << L"   비넷 "
                << (renderer->VignetteEnabled() ? L"켜짐" : L"꺼짐") << L"   가장자리 흐림 "
                << (renderer->EdgeBlurEnabled() ? L"켜짐" : L"꺼짐") << L"   노출 " << std::fixed
                << std::setprecision(1) << renderer->Exposure();
    }
    else
    {
        effects << L"후처리 꺼짐 · 기본 화면";
    }

    if (help)
    {
        Text(24, 158, status.str(), Color(.60f, .72f, .83f));
        Text(24, 184, effects.str(), Color(.60f, .78f, .84f));
        const int bottom = renderer->Height();
        Text(24, bottom - 102, L"이동: WASD / 방향키   달리기: 스페이스   확대·축소: 마우스 휠 / + / -",
             Color(.80f, .86f, .94f));
        Text(24, bottom - 76, L"후처리: P   빛 번짐: B   비넷: V   가장자리 흐림: F   노출 감소/증가: [ / ]",
             Color(.80f, .86f, .94f));
        Text(24, bottom - 50, L"청크: C   사거리: Q   일시정지: Tab   훈련 재시작: R   도움말: H   종료: Esc",
             Color(.60f, .72f, .83f));
        Text(24, bottom - 24, L"사거리 안의 가까운 적을 자동 공격합니다. 아이템에 접근하면 자동 수집합니다.",
             Color(.48f, .59f, .72f));
    }
}
