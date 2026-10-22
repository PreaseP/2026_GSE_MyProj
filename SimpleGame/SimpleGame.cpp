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
#include "StartMenu.h"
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
#include <exception>
#include <stdexcept>
#include <utility>

namespace
{
    std::unique_ptr<Renderer> renderer;
    std::unique_ptr<KoreanText> koreanText;
    std::unique_ptr<KoreanText> menuText;
    std::unique_ptr<PrototypeWorld> world;
    StartMenu startMenu;
    SaveGame saves;
    FrameProfiler profiler;
    MonitoringPublisher monitor;
    bool keys[256] = {}, arrows[4] = {}, visible = true, help = true, paused = false;
    bool profilerReady = false;
    int activeSlot = -1;
    bool returnAfterSave = false;
    std::wstring saveNotice;
    float saveNoticeTime = 0;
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

    void RefreshMenuState()
    {
        startMenu.SetSlots(saves.Slots());
        startMenu.SetSaving(saves.Busy(), returnAfterSave);
    }

    bool BeginSave(bool returnToMenu)
    {
        if (!world || saves.Busy() || activeSlot < 0)
        {
            startMenu.Notice(L"저장 중입니다. 완료 후 다시 선택해 주세요.");
            return false;
        }
        try
        {
            // Copy values at confirmation time; encoding and disk I/O happen on the worker.
            if (!saves.Request(activeSlot, SaveGame::Capture(*world)))
            {
                throw std::runtime_error("Cannot start save worker");
            }
            returnAfterSave = returnToMenu;
            paused = returnToMenu;
            ClearInput();
            previous = Clock::now();
            saveNotice = L"저장 중...";
            saveNoticeTime = 0;
            startMenu.Notice(returnToMenu ? L"저장 후 메인 메뉴로 이동 중입니다." : L"");
            RefreshMenuState();
            return true;
        }
        catch (const std::exception&)
        {
            saveNotice = L"저장을 시작하지 못했습니다. 권한·공간을 확인해 주세요.";
            saveNoticeTime = 12;
            startMenu.Notice(L"저장을 시작하지 못했습니다. 다시 시도해 주세요.");
            return false;
        }
    }

    void ReturnToTitle()
    {
        monitor.Stop();
        if (profilerReady)
        {
            profiler.FlushFiles();
            profiler.Shutdown();
            profilerReady = false;
        }
        world.reset();
        activeSlot = -1;
        paused = returnAfterSave = false;
        ClearInput();
        startMenu.ShowTitle();
        RefreshMenuState();
        previous = Clock::now();
    }

    void HandleMenuAction(StartMenu::Action action)
    {
        if (action == StartMenu::Action::Quit)
        {
            glutLeaveMainLoop();
            return;
        }
        if (action == StartMenu::Action::Resume && world)
        {
            paused = false;
            ClearInput();
            previous = Clock::now();
            return;
        }
        if ((action == StartMenu::Action::Save || action == StartMenu::Action::MainMenu) && world)
        {
            BeginSave(action == StartMenu::Action::MainMenu);
            return;
        }
        if ((action != StartMenu::Action::NewGame && action != StartMenu::Action::Load) || world)
        {
            return;
        }
        ClearInput();
        paused = false;
        try
        {
            const int slot = startMenu.ChosenSlot();
            if (slot < 0 || slot >= SaveGame::SlotCount)
            {
                return;
            }
            SaveGame::Snapshot snapshot;
            if (action == StartMenu::Action::Load)
            {
                std::wstring error;
                if (!saves.Load(slot, snapshot, error))
                {
                    startMenu.Notice(error);
                    return;
                }
            }
            auto candidate = std::unique_ptr<PrototypeWorld>(new PrototypeWorld());
            if (action == StartMenu::Action::Load)
            {
                SaveGame::Restore(snapshot, *candidate, renderer->Width(), renderer->Height());
            }
            else
            {
                candidate->Update(0, 0, 0, false, renderer->Width(), renderer->Height());
            }
            profiler.Initialize(*renderer);
            profilerReady = true;
            monitor.Start();
            world = std::move(candidate);
            activeSlot = slot;
            saveNotice.clear();
            saveNoticeTime = 0;
            nextSnapshot = previous = Clock::now();
            std::size_t residents = 0, monsters = 0;
            for (const auto& person : world->Society().People())
            {
                if (person.job == WorldSociety::Job::Machine)
                {
                    ++monsters;
                }
                else if (person.job != WorldSociety::Job::Player)
                {
                    ++residents;
                }
            }
            std::cout << u8"슬롯 " << activeSlot + 1 << u8" 게임 시작: 마을 "
                      << world->Society().Towns().size() << u8"곳 / NPC " << residents << u8"명 / 고장 드론 "
                      << monsters << u8"기\n";
            if (action == StartMenu::Action::NewGame)
            {
                BeginSave(false); // Explicit new-game selection creates/replaces the chosen slot.
            }
        }
        catch (const std::exception& error)
        {
            monitor.Stop();
            profiler.Shutdown();
            profilerReady = false;
            world.reset();
            activeSlot = -1;
            startMenu.Notice(L"게임을 준비하지 못했습니다. 다시 시도해 주세요.");
            std::cerr << "Game initialization failed: " << error.what() << "\n";
        }
        glutPostRedisplay();
    }

    void RenderScene()
    {
        if (!renderer)
        {
            return;
        }

        if (!world)
        {
            koreanText->BeginFrame();
            menuText->BeginFrame();
            startMenu.Draw(renderer->Width(), renderer->Height(), *koreanText, *menuText);
            glutSwapBuffers();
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
        renderer->Begin(world->CameraX(), world->CameraY(), world->Scale());
        world->Draw(*renderer);
        timing.collectMs = elapsed();
        renderer->Flush();
        timing.flushMs = elapsed();
        renderer->Present();
        timing.postMs = elapsed();
        glDisable(GL_DEPTH_TEST);
        if (koreanText)
        {
            koreanText->BeginFrame();
            world->DrawOverlay(*renderer, *koreanText, help, paused);
            if (!paused)
            {
                world->Interaction().Draw(*renderer, *koreanText, *world);
            }
            if (saves.Busy() || saveNoticeTime > 0)
            {
                koreanText->Draw(24, renderer->Height() - 24, renderer->Height(), saveNotice,
                                 Color(.2f, .9f, .95f));
            }
        }
        if (paused)
        {
            menuText->BeginFrame();
            startMenu.Draw(renderer->Width(), renderer->Height(), *koreanText, *menuText);
        }
        timing.hudMs = elapsed();
        glutSwapBuffers();
        timing.swapMs = elapsed();
        profiler.EndFrame(*renderer, timing, *world, koreanText ? koreanText->FrameCalls() : 0, paused);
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

        SaveGame::Result result;
        if (saves.Poll(result))
        {
            saveNotice = result.message;
            saveNoticeTime = result.success ? 4 : 12;
            if (returnAfterSave && result.success)
            {
                ReturnToTitle();
            }
            else if (returnAfterSave)
            {
                returnAfterSave = false;
                startMenu.Notice(result.message);
            }
            else if (paused)
            {
                startMenu.Notice(result.message);
            }
        }
        RefreshMenuState();
        saveNoticeTime = (std::max)(0.0f, saveNoticeTime - dt);

        if (!world && visible)
        {
            startMenu.Update(dt);
        }
        if (world && !paused)
        {
            const float horizontal =
                float(keys['d'] || keys['D'] || arrows[1]) - float(keys['a'] || keys['A'] || arrows[0]);
            const float vertical =
                float(keys['s'] || keys['S'] || arrows[3]) - float(keys['w'] || keys['W'] || arrows[2]);
            const auto updateStarted = Clock::now();
            if (keys['w'] || keys['W'] || keys['a'] || keys['A'] || keys['s'] || keys['S'] || keys['d'] ||
                keys['D'] || arrows[0] || arrows[1] || arrows[2] || arrows[3])
            {
                world->Interaction().CancelMovement();
            }
            const bool wasTrading = world->Interaction().Trading();
            world->Update(dt, horizontal, vertical, keys[' '], renderer->Width(), renderer->Height());
            if (world->Interaction().Trading() != wasTrading)
            {
                ClearInput();
            }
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
        if (world && now >= nextSnapshot)
        {
            monitor.Publish(MonitoringSnapshot::Serialize(world->Society(), paused, world->Seed(),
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

        if (!world || paused)
        {
            if (key == 'w' || key == 'W')
            {
                startMenu.Move(-1);
            }
            else if (key == 's' || key == 'S' || key == 9)
            {
                startMenu.Move(key == 9 && (glutGetModifiers() & GLUT_ACTIVE_SHIFT) ? -1 : 1);
            }
            else if (key == 13 || key == ' ')
            {
                HandleMenuAction(startMenu.Activate());
            }
            else if (key == 27)
            {
                HandleMenuAction(startMenu.Back());
            }
            glutPostRedisplay();
            return;
        }

        const bool wasTrading = world->Interaction().Trading();
        if (world->Interaction().Key(key, *world))
        {
            if (wasTrading)
            {
                ClearInput();
            }
            return;
        }
        if (key == 'w' || key == 'W' || key == 'a' || key == 'A' || key == 's' || key == 'S' || key == 'd' ||
            key == 'D')
        {
            world->Interaction().CancelMovement();
        }
        switch (key)
        {
            case 9:
            case 27:
                paused = true;
                ClearInput();
                world->Interaction().Suspend(world->Society());
                startMenu.ShowPause();
                RefreshMenuState();
                break;
            case 'q':
            case 'Q':
                world->ToggleRange();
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
                    world->SocietyAction(static_cast<char>(key >= 'A' && key <= 'Z' ? key + 32 : key));
                }
                break;
            case 'c':
            case 'C':
                world->ToggleChunks();
                break;
            case 'r':
            case 'R':
                ClearInput();
                paused = false;
                world->Reset();
                world->Update(0, 0, 0, false, renderer->Width(), renderer->Height());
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
                world->Zoom(.1f);
                break;
            case '-':
            case '_':
                world->Zoom(-.1f);
                break;
        }
    }

    void KeyUp(unsigned char key, int, int)
    {
        keys[key] = false;
    }

    void SpecialDown(int key, int, int)
    {
        if (!world || paused)
        {
            if (key == GLUT_KEY_UP || key == GLUT_KEY_DOWN || key == GLUT_KEY_LEFT || key == GLUT_KEY_RIGHT)
            {
                startMenu.Move(key == GLUT_KEY_UP || key == GLUT_KEY_LEFT ? -1 : 1);
                glutPostRedisplay();
            }
            return;
        }
        int index = ArrowIndex(key);

        if (index >= 0)
        {
            if (world->Interaction().Trading())
            {
                if (key == GLUT_KEY_UP || key == GLUT_KEY_DOWN)
                {
                    world->Interaction().SelectOffer(key == GLUT_KEY_UP ? -1 : 1);
                }
                return;
            }
            world->Interaction().CancelMovement();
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
        if (world && !paused && !world->Interaction().Trading())
        {
            world->Zoom(direction * .1f);
        }
    }

    void MouseMotion(int x, int y)
    {
        if ((!world || paused) && renderer)
        {
            startMenu.Hover(x, y, renderer->Width(), renderer->Height());
            glutPostRedisplay();
        }
        else if (world && renderer)
        {
            world->Interaction().Pointer(x, y, *world, renderer->Width(), renderer->Height());
            glutPostRedisplay();
        }
    }

    void MouseClick(int button, int state, int x, int y)
    {
        if ((!world || paused) && renderer && button == GLUT_LEFT_BUTTON && state == GLUT_DOWN)
        {
            HandleMenuAction(startMenu.Click(x, y, renderer->Width(), renderer->Height()));
            glutPostRedisplay();
        }
        else if (world && !paused && renderer && state == GLUT_DOWN &&
                 (button == GLUT_LEFT_BUTTON || button == GLUT_RIGHT_BUTTON))
        {
            const bool wasTrading = world->Interaction().Trading();
            world->Interaction().Click(button == GLUT_RIGHT_BUTTON, x, y, *world, renderer->Width(),
                                       renderer->Height());
            if (world->Interaction().Trading() != wasTrading)
            {
                ClearInput();
            }
            glutPostRedisplay();
        }
    }

    void Reshape(int width, int height)
    {
        if (renderer)
        {
            renderer->Resize(width, height);
            if (world)
            {
                world->Interaction().RefreshHover(*world, renderer->Width(), renderer->Height());
            }
        }
    }

    void Visibility(int state)
    {
        visible = state == GLUT_VISIBLE;
        if (profilerReady)
        {
            profiler.Reset();
        }
        ClearInput();
        previous = Clock::now();
        if (!visible && world)
        {
            world->Interaction().Suspend(world->Society());
        }
    }

    void Entry(int state)
    {
        if (state == GLUT_LEFT)
        {
            ClearInput();
            if (world)
            {
                world->Interaction().Leave();
            }
        }
    }

    void Close()
    {
        if (profilerReady)
        {
            profiler.FlushFiles();
        }
        world.reset();
        menuText.reset();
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
    menuText.reset(new KoreanText(24));

    if (!koreanText->IsInitialized() || !menuText->IsInitialized())
    {
        std::cerr << u8"한글 글꼴을 초기화하지 못했습니다. 윈도우 글꼴 설정을 확인해 주세요.\n";
        menuText.reset();
        koreanText.reset();
        renderer.reset();
        glutDestroyWindow(window);
        return 1;
    }

    glutDisplayFunc(RenderScene);
    glutReshapeFunc(Reshape);
    glutKeyboardFunc(KeyDown);
    glutKeyboardUpFunc(KeyUp);
    glutSpecialFunc(SpecialDown);
    glutSpecialUpFunc(SpecialUp);
    glutMouseWheelFunc(MouseWheel);
    glutMouseFunc(MouseClick);
    glutPassiveMotionFunc(MouseMotion);
    glutMotionFunc(MouseMotion);
    glutVisibilityFunc(Visibility);
    glutEntryFunc(Entry);
    glutCloseFunc(Close);
    glutIgnoreKeyRepeat(1);
    glutSetCursor(GLUT_CURSOR_LEFT_ARROW);
    saves.Initialize();
    RefreshMenuState();
    previous = Clock::now();
    glutTimerFunc(16, Tick, 0);
    std::cout << u8"이동: WASD/방향키 | 달리기: 스페이스 | 확대·축소: 휠 | 청크 경계: C | 훈련 재시작: R | "
                 u8"도움말: H | 정지 메뉴: Esc\n";
    std::cout << u8"후처리: P | 빛 번짐: B | 비넷: V | 가장자리 흐림: F | 노출 감소/증가: [ / ]\n";
    std::cout << u8"드론 자동 공격 | E: 부품 판매 | T: 치료 | Y: 강화 | K: PK | N: NPC 선택\n";
    std::cout << u8"시작 화면: 새 게임 / 이어하기 / 불러오기 / 게임 종료\n";
    std::cout << u8"세이브 슬롯 3개 | Esc: 게임 재개 / 저장 / 메인 메뉴 이동 / 게임 종료\n";
    std::cout
        << u8"성능 로그: 약 1초 간격 | DrawCall은 월드·후처리 glDraw* 호출 횟수 (HUD glCallList 제외)\n";
    std::cout << u8"모니터링: monitoring/start_monitor.cmd → http://127.0.0.1:8765 (JSON 0.5초 간격)\n";
    glutMainLoop();
    saves.Wait();
    monitor.Stop();
    profiler.Shutdown();
    // Close callback releases GPU objects while the context still exists.
    return 0;
}
