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
#include "FrameProfiler.h"
#include "MonitoringSnapshot.h"
#include "MonitoringPublisher.h"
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
    FrameProfiler profiler;
    MonitoringPublisher monitor;
    bool keys[256] = {}, arrows[4] = {}, visible = true, help = true, paused = false;
    using Clock = std::chrono::steady_clock;
    Clock::time_point previous = Clock::now();
    Clock::time_point nextSnapshot = Clock::now();
    std::uint64_t snapshotSequence = 0;
    const std::string monitorSession =
        std::to_string(GetCurrentProcessId()) + "-" +
        std::to_string(std::chrono::system_clock::now().time_since_epoch().count());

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

    void RenderScene()
    {
        if (!renderer)
        {
            return;
        }

        FrameTiming timing;
        auto stage = Clock::now();
        const auto elapsed = [&]()
        {
            const auto now = Clock::now();
            const double ms = std::chrono::duration<double, std::milli>(now - stage).count();
            stage = now;
            return ms;
        };
        renderer->Begin(world.CameraX(), world.CameraY(), world.Scale());
        world.Draw(*renderer);
        timing.collectMs = elapsed();
        renderer->Flush();
        timing.flushMs = elapsed();
        renderer->Present();
        timing.postMs = elapsed();
        glDisable(GL_DEPTH_TEST);
        if (koreanText)
        {
            koreanText->BeginFrame();
            world.DrawOverlay(*renderer, *koreanText, help, paused);
        }
        timing.hudMs = elapsed();
        glutSwapBuffers();
        timing.swapMs = elapsed();
        profiler.EndFrame(*renderer, timing, world, koreanText ? koreanText->FrameCalls() : 0, paused);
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

        if (!paused)
        {
            const float horizontal =
                float(keys['d'] || keys['D'] || arrows[1]) - float(keys['a'] || keys['A'] || arrows[0]);
            const float vertical =
                float(keys['s'] || keys['S'] || arrows[3]) - float(keys['w'] || keys['W'] || arrows[2]);
            const auto updateStarted = Clock::now();
            world.Update(dt, horizontal, vertical, keys[' '], renderer->Width(), renderer->Height());
            if (visible)
            {
                profiler.AddUpdateTime(
                    std::chrono::duration<double, std::milli>(Clock::now() - updateStarted).count());
            }
        }
        if (visible)
        {
            glutPostRedisplay();
        }
        if (now >= nextSnapshot)
        {
            monitor.Publish(MonitoringSnapshot::Serialize(world.Society(), paused, world.Seed(),
                                                          monitorSession, ++snapshotSequence));
            nextSnapshot = now + std::chrono::milliseconds(500);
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
                world.ToggleRange();
                break;
            case 'e':
            case 'E':
            case 't':
            case 'T':
            case 'y':
            case 'Y':
            case 'k':
            case 'K':
            case 'n':
            case 'N':
                if (!paused)
                {
                    world.SocietyAction(static_cast<char>(key >= 'A' && key <= 'Z' ? key + 32 : key));
                }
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
        profiler.Reset();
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
        profiler.FlushFiles();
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

    SetWindowTextW(WindowFromDC(wglGetCurrentDC()), L"전승의 도시 | 살아가는 오픈월드");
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
    std::cout << u8"드론 자동 공격 | E: 부품 판매 | T: 치료 | Y: 강화 | K: PK | N: NPC 선택\n";
    size_t npcCount = 0, monsterCount = 0;
    for (const auto& person : world.Society().People())
    {
        if (person.job == WorldSociety::Job::Machine)
        {
            ++monsterCount;
        }
        else if (person.job != WorldSociety::Job::Player)
        {
            ++npcCount;
        }
    }
    std::cout << u8"마을 " << world.Society().Towns().size() << u8"곳 / NPC " << npcCount
              << u8"명 / 고장 드론 " << monsterCount << u8"기 · 사망 즉시 부활 · R: 월드 전체 초기화\n";
    std::cout
        << u8"성능 로그: 약 1초 간격 | DrawCall은 월드·후처리 glDraw* 호출 횟수 (HUD glCallList 제외)\n";
    profiler.Initialize(*renderer);
    monitor.Start();
    std::cout << u8"모니터링: monitoring/start_monitor.cmd → http://127.0.0.1:8765 (JSON 0.5초 간격)\n";
    glutMainLoop();
    monitor.Stop();
    profiler.Shutdown();
    // Close callback releases GPU objects while the context still exists.
    return 0;
}
