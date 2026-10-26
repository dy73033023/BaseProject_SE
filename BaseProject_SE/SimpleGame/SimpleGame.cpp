/*
Copyright 2022 Lee Taek Hee (Tech University of Korea)
This program is free software under the What The Hell License.
*/
#include "stdafx.h"
#define NOMINMAX
#include <windows.h>
#include <iostream>
#include <memory>
#include <string>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <mmsystem.h>
#include "Dependencies/glew.h"
#include "Dependencies/freeglut.h"
#include "Renderer.h"
#include "GameSession.h"
#include "Profiler.h"
#include "WorldMonitor.h"

#pragma comment(lib, "winmm.lib")

namespace
{
    std::unique_ptr<Renderer> renderer;
    std::unique_ptr<GameSession> game;
    std::unique_ptr<WorldMonitor> monitor;
    using FrameClock = std::chrono::steady_clock;
    FrameClock::time_point previousFrame, nextFrame;
    bool synchronizedSwap = false;
    bool visible = true;
    HWND gameWindow = nullptr;

    void OpenWorldMonitor()
    {
        wchar_t executable[32768] = {};
        const DWORD length = GetModuleFileNameW(nullptr, executable, 32768);

        if (length == 0 || length >= 32768)
        {
            return;
        }

        const std::wstring path(executable, length);
        const std::wstring directory = path.substr(0, path.find_last_of(L"\\/")) + L"\\Monitor";
        const std::wstring script = directory + L"\\launch.py";

        if (GetFileAttributesW(script.c_str()) == INVALID_FILE_ATTRIBUTES)
        {
            OutputDebugStringW(L"monitor.launch: Monitor/launch.py is missing. Rebuild the solution.\n");
            return;
        }

        for (const auto command : {L"py.exe -3", L"python.exe"})
        {
            std::wstring arguments = std::wstring(command) + L" \"" + script + L"\" --game-window " +
                                     std::to_wstring(reinterpret_cast<UINT_PTR>(gameWindow));
            STARTUPINFOW startup = {};
            startup.cb = sizeof(startup);
            PROCESS_INFORMATION process = {};

            if (CreateProcessW(nullptr, &arguments[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr,
                               directory.c_str(), &startup, &process))
            {
                CloseHandle(process.hThread);
                CloseHandle(process.hProcess);
                return;
            }
        }

        OutputDebugStringW(
            L"monitor.launch: Python 3.9+ was not found. Install Python or use Monitor/StartMonitor.cmd.\n");
    }

    void Display()
    {
        if (game)
        {
            Profiler::Get().BeginFrame();
            const auto start = FrameClock::now();
            float elapsed = std::min(.05f, std::chrono::duration<float>(start - previousFrame).count());
            previousFrame = start;
            if (GetForegroundWindow() != gameWindow || !visible)
                game->ClearInput();
            else
            {
                // Tolerate normal 60 Hz jitter without a second near-zero simulation traversal.
                const int steps = std::max(1, int(std::ceil(elapsed / .020f)));
                const float step = elapsed / steps;
                PROFILE_COUNT("simulation.step_count", steps);
                for (int i = 0; i < steps; ++i)
                {
                    game->Update(step);
                }
            }
            game->Draw();
            {
                PROFILE_SCOPE("frame.present_wait");
                glutSwapBuffers();
            }
            Profiler::Get().EndFrame();
            nextFrame = start + std::chrono::microseconds(16667);
        }
    }

    void Resize(int w, int h)
    {
        if (renderer)
            renderer->Resize(w, h);
    }

    void KeyDown(unsigned char key, int, int)
    {
        if (game)
            game->Key(key, true);
    }

    void KeyUp(unsigned char key, int, int)
    {
        if (game)
            game->Key(key, false);
    }

    void Mouse(int button, int state, int x, int y)
    {
        if (game)
        {
            game->Aim(renderer->MousePosition(x, y));
            game->Mouse(button, state == GLUT_DOWN);
        }
    }

    void Motion(int x, int y)
    {
        if (game)
            game->Aim(renderer->MousePosition(x, y));
    }

    void Visibility(int state)
    {
        visible = state == GLUT_VISIBLE;
        if (game)
            game->ClearInput();
    }

    void Close()
    {
        monitor.reset();
        game.reset();
        renderer.reset();
    }

    void ScheduleFrame()
    {
        if (!game)
            return;
        if (monitor && monitor->Due())
        {
            PROFILE_SCOPE("monitor.publish");
            const auto snapshot = game->MonitorSnapshot();
            PROFILE_COUNT("monitor.snapshot_bytes", snapshot.size());
            monitor->Publish(snapshot, renderer->LastFrameDrawCalls(), visible && GetForegroundWindow() == gameWindow);
        }
        if (!visible)
        {
            previousFrame = FrameClock::now();
            PROFILE_SCOPE("frame.hidden_sleep");
            Sleep(10);
            return;
        }
        // Swap interval paces supported displays. Otherwise wait only the remainder of 16.67 ms.
        if (!synchronizedSwap && FrameClock::now() < nextFrame)
        {
            PROFILE_SCOPE("frame.limiter_sleep");
            Sleep(1);
            return;
        }
        glutPostRedisplay();
    }
} // namespace

int main(int argc, char** argv)
{
    glutInit(&argc, argv);
    glutInitContextVersion(3, 3);
    glutInitContextProfile(GLUT_CORE_PROFILE);
    glutInitDisplayMode(GLUT_DOUBLE | GLUT_RGBA);
    glutInitWindowSize(1280, 800);
    glutCreateWindow(" ");
    gameWindow = WindowFromDC(wglGetCurrentDC());
    SetWindowTextW(gameWindow, L"카다쿠 변경 · 오픈월드 RPG / Tab 의뢰 수첩");
    glutSetOption(GLUT_ACTION_ON_WINDOW_CLOSE, GLUT_ACTION_GLUTMAINLOOP_RETURNS);
    glewExperimental = GL_TRUE;
    GLenum status = glewInit();
    if (status != GLEW_OK || !GLEW_VERSION_3_3)
    {
        MessageBoxW(gameWindow, L"그래픽 초기화에 실패했습니다. OpenGL 3.3 지원과 그래픽 드라이버를 확인하십시오.",
                    L"그래픽 초기화 오류", MB_OK | MB_ICONERROR);
        return 1;
    }
    // GLEW can leave GL_INVALID_ENUM when initializing a core context.
    while (glGetError() != GL_NO_ERROR)
    {
    }
    Profiler::Get().Metadata("gpu_renderer", reinterpret_cast<const char*>(glGetString(GL_RENDERER)));
    Profiler::Get().Metadata("gl_version", reinterpret_cast<const char*>(glGetString(GL_VERSION)));
    renderer.reset(new Renderer(1280, 800));
    if (!renderer->IsInitialized())
    {
        MessageBoxW(
            gameWindow,
            L"렌더러 초기화에 실패했습니다. 콘솔 오류와 실행 파일 옆 Resource 폴더의 메시 캐시·텍스처를 확인하십시오.",
            L"렌더링 초기화 오류", MB_OK | MB_ICONERROR);
        renderer.reset();
        return 1;
    }
    game.reset(new GameSession(*renderer));
    monitor.reset(new WorldMonitor());
    OpenWorldMonitor();
    glutIgnoreKeyRepeat(1);
    glutDisplayFunc(Display);
    glutReshapeFunc(Resize);
    glutKeyboardFunc(KeyDown);
    glutKeyboardUpFunc(KeyUp);
    glutMouseFunc(Mouse);
    glutMotionFunc(Motion);
    glutPassiveMotionFunc(Motion);
    glutVisibilityFunc(Visibility);
    glutCloseFunc(Close);
    using SetSwapInterval = BOOL(WINAPI*)(int);
    const auto swapInterval = reinterpret_cast<SetSwapInterval>(wglGetProcAddress("wglSwapIntervalEXT"));
    if (swapInterval)
        synchronizedSwap = swapInterval(1) == TRUE;
    Profiler::Get().Metadata("vsync_requested", synchronizedSwap ? "true" : "false");
    const bool timerResolution = timeBeginPeriod(1) == TIMERR_NOERROR;
    previousFrame = nextFrame = FrameClock::now();
    glutIdleFunc(ScheduleFrame);
    glutMainLoop();
    if (timerResolution)
        timeEndPeriod(1);
    return 0;
}
