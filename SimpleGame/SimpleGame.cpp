/*
Copyright 2022 Lee Taek Hee (Tech University of Korea)
This program is free software: you can redistribute it and/or modify
it under the terms of the What The Hell License. Do it plz.
This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY.
*/
#include "stdafx.h"
#include "Renderer.h"
#include "PrototypeWorld.h"
#include "KoreanText.h"
#include "Dependencies/freeglut.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <iostream>
#include <memory>
#include <string>
#include <sstream>
#include <iomanip>

namespace
{
    std::unique_ptr<Renderer> renderer;
    std::unique_ptr<KoreanText> koreanText;
    PrototypeWorld world;
    bool keys[256] = {}, arrows[4] = {}, visible = true, help = true, paused = false;
    using Clock = std::chrono::steady_clock;
    Clock::time_point previous = Clock::now();

    int ArrowIndex(int key)
    {
        switch (key)
        {
            case GLUT_KEY_LEFT:
                return 0;
            case GLUT_KEY_RIGHT:
                return 1;
            case GLUT_KEY_UP:
                return 2;
            case GLUT_KEY_DOWN:
                return 3;
            default:
                return -1;
        }
    }

    void ClearInput()
    {
        std::fill(keys, keys + 256, false);
        std::fill(arrows, arrows + 4, false);
    }

    void Text(int x, int y, const std::wstring& text, Color color)
    {
        if (koreanText)
        {
            koreanText->Draw(x, y, renderer->Height(), text, color);
        }
    }

    void RenderScene()
    {
        if (!renderer)
        {
            return;
        }

        renderer->Begin(world.CameraX(), world.CameraY(), world.Scale());
        world.Draw(*renderer);
        renderer->Flush();
        renderer->Present();
        // Compatibility context is intentional: Unicode HUD uses Windows font bitmaps.
        glDisable(GL_DEPTH_TEST);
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
            effects << L"후처리 켜짐   빛 번짐 " << (renderer->BloomEnabled() ? L"켜짐" : L"꺼짐")
                    << L"   비넷 " << (renderer->VignetteEnabled() ? L"켜짐" : L"꺼짐")
                    << L"   가장자리 흐림 " << (renderer->EdgeBlurEnabled() ? L"켜짐" : L"꺼짐")
                    << L"   노출 " << std::fixed << std::setprecision(1) << renderer->Exposure();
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
            Text(24, bottom - 76,
                 L"후처리: P   빛 번짐: B   비넷: V   가장자리 흐림: F   노출 감소/증가: [ / ]",
                 Color(.80f, .86f, .94f));
            Text(24, bottom - 50,
                 L"청크: C   사거리: Q   일시정지: Tab   훈련 재시작: R   도움말: H   종료: Esc",
                 Color(.60f, .72f, .83f));
            Text(24, bottom - 24,
                 L"사거리 안의 가까운 적을 자동 공격합니다. 아이템에 접근하면 자동 수집합니다.",
                 Color(.48f, .59f, .72f));
        }

        glutSwapBuffers();
    }

    void Tick(int)
    {
        if (!renderer)
        {
            return;
        }

        const auto now = Clock::now();
        float dt = std::chrono::duration<float>(now - previous).count();
        previous = now;
        dt = (std::min)(dt, .05f);

        if (visible)
        {
            const float horizontal =
                float(keys['d'] || keys['D'] || arrows[1]) - float(keys['a'] || keys['A'] || arrows[0]);
            const float vertical =
                float(keys['s'] || keys['S'] || arrows[3]) - float(keys['w'] || keys['W'] || arrows[2]);
            if (!paused)
            {
                world.Update(dt, horizontal, vertical, keys[' '], renderer->Width(), renderer->Height());
            }
            glutPostRedisplay();
        }

        glutTimerFunc(16, Tick, 0);
    }

    void KeyDown(unsigned char key, int, int)
    {
        const bool first = !keys[key];
        keys[key] = true;

        if (!first)
        {
            return;
        }

        switch (key)
        {
            case 9:
                paused = !paused;
                ClearInput();
                break;
            case 'q':
            case 'Q':
                world.Level().ToggleRange();
                break;
            case 27:
                glutLeaveMainLoop();
                break;
            case 'c':
            case 'C':
                world.ToggleChunks();
                break;
            case 'r':
            case 'R':
                ClearInput();
                paused = false;
                world.Reset();
                world.Update(0, 0, 0, false, renderer->Width(), renderer->Height());
                break;
            case 'h':
            case 'H':
                help = !help;
                break;
            case 'p':
            case 'P':
                renderer->TogglePostProcessing();
                break;
            case 'b':
            case 'B':
                renderer->ToggleBloom();
                break;
            case 'v':
            case 'V':
                renderer->ToggleVignette();
                break;
            case 'f':
            case 'F':
                renderer->ToggleEdgeBlur();
                break;
            case '[':
                renderer->AdjustExposure(-.1f);
                break;
            case ']':
                renderer->AdjustExposure(.1f);
                break;
            case '+':
            case '=':
                world.Zoom(.1f);
                break;
            case '-':
            case '_':
                world.Zoom(-.1f);
                break;
        }
    }

    void KeyUp(unsigned char key, int, int)
    {
        keys[key] = false;
    }

    void SpecialDown(int key, int, int)
    {
        int index = ArrowIndex(key);

        if (index >= 0)
        {
            arrows[index] = true;
        }
    }

    void SpecialUp(int key, int, int)
    {
        int index = ArrowIndex(key);

        if (index >= 0)
        {
            arrows[index] = false;
        }
    }

    void MouseWheel(int, int direction, int, int)
    {
        world.Zoom(direction * .1f);
    }

    void Reshape(int width, int height)
    {
        if (renderer)
        {
            renderer->Resize(width, height);
        }
    }

    void Visibility(int state)
    {
        visible = state == GLUT_VISIBLE;
        ClearInput();
        previous = Clock::now();
    }

    void Entry(int state)
    {
        if (state == GLUT_LEFT)
        {
            ClearInput();
        }
    }

    void Close()
    {
        koreanText.reset();
        renderer.reset();
    }
} // namespace

int main(int argc, char** argv)
{
    SetConsoleOutputCP(CP_UTF8);
    glutInit(&argc, argv);
    glutInitContextVersion(3, 3);
    glutInitContextProfile(GLUT_COMPATIBILITY_PROFILE);
    glutInitDisplayMode(GLUT_DOUBLE | GLUT_RGBA | GLUT_DEPTH);
    glutInitWindowSize(1280, 800);
    const int window = glutCreateWindow("");

    if (window <= 0)
    {
        return 1;
    }

    SetWindowTextW(WindowFromDC(wglGetCurrentDC()), L"전승의 도시 | 레벨 1: 파밍 훈련");
    glutSetOption(GLUT_ACTION_ON_WINDOW_CLOSE, GLUT_ACTION_GLUTMAINLOOP_RETURNS);
    glewExperimental = GL_TRUE;
    const GLenum result = glewInit();

    if (result != GLEW_OK || !GLEW_VERSION_3_3)
    {
        std::cerr << u8"OpenGL 3.3 호환 모드가 필요합니다. 그래픽 드라이버를 확인해 주세요. 초기화 코드: "
                  << result << "\n";
        glutDestroyWindow(window);
        return 1;
    }

    renderer.reset(new Renderer(1280, 800));

    if (!renderer->IsInitialized())
    {
        std::cerr << u8"렌더러 초기화에 실패했습니다. 실행 파일 옆 Shaders 폴더를 확인해 주세요.\n";
        renderer.reset();
        glutDestroyWindow(window);
        return 1;
    }

    koreanText.reset(new KoreanText());

    if (!koreanText->IsInitialized())
    {
        std::cerr << u8"한글 글꼴을 초기화하지 못했습니다. 윈도우 글꼴 설정을 확인해 주세요.\n";
        koreanText.reset();
        renderer.reset();
        glutDestroyWindow(window);
        return 1;
    }

    world.Update(0, 0, 0, false, 1280, 800);
    glutDisplayFunc(RenderScene);
    glutReshapeFunc(Reshape);
    glutKeyboardFunc(KeyDown);
    glutKeyboardUpFunc(KeyUp);
    glutSpecialFunc(SpecialDown);
    glutSpecialUpFunc(SpecialUp);
    glutMouseWheelFunc(MouseWheel);
    glutVisibilityFunc(Visibility);
    glutEntryFunc(Entry);
    glutCloseFunc(Close);
    glutIgnoreKeyRepeat(1);
    previous = Clock::now();
    glutTimerFunc(16, Tick, 0);
    std::cout << u8"이동: WASD/방향키 | 달리기: 스페이스 | 확대·축소: 휠 | 청크 경계: C | 훈련 재시작: R | "
                 u8"도움말: H | 종료: Esc\n";
    std::cout << u8"후처리: P | 빛 번짐: B | 비넷: V | 가장자리 흐림: F | 노출 감소/증가: [ / ]\n";
    std::cout << u8"자동 공격 | Q: 사거리 표시 | Tab: 일시정지 | 모든 아이템은 접근 시 자동 수집\n";
    glutMainLoop();
    // Close callback releases GPU objects while the context still exists.
    return 0;
}
