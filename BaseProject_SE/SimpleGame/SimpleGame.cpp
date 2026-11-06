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
#include "GameWindow.h"
#include "WindowInput.h"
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
    GLFWwindow* window = nullptr;

    struct TimerResolution
    {
        bool active = timeBeginPeriod(1) == TIMERR_NOERROR;

        ~TimerResolution()
        {
            if (active)
                timeEndPeriod(1);
        }
    };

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
                glfwSwapBuffers(window);
            }
            Profiler::Get().EndFrame();
            nextFrame = start + std::chrono::microseconds(16667);
        }
    }

    void Motion(GLFWwindow* handle, double x, double y)
    {
        if (!game || !renderer)
            return;
        int width = 0, height = 0, framebufferWidth = 0, framebufferHeight = 0;
        glfwGetWindowSize(handle, &width, &height);
        glfwGetFramebufferSize(handle, &framebufferWidth, &framebufferHeight);
        const auto pixel = WindowInput::FramebufferCursor(x, y, width, height, framebufferWidth, framebufferHeight);
        game->Aim(renderer->MousePosition(static_cast<int>(pixel[0]), static_cast<int>(pixel[1])));
    }

    void Resize(GLFWwindow* handle, int width, int height)
    {
        visible = width > 0 && height > 0 && !glfwGetWindowAttrib(handle, GLFW_ICONIFIED);
        if (renderer && visible)
            renderer->Resize(width, height);
        double x = 0, y = 0;
        glfwGetCursorPos(handle, &x, &y);
        Motion(handle, x, y);
    }

    void Key(GLFWwindow*, int key, int, int action, int)
    {
        if (!game || action == GLFW_REPEAT)
            return;
        const int gameplayKey = WindowInput::GameplayKey(key);
        if (gameplayKey >= 0)
            game->Key(static_cast<unsigned char>(gameplayKey), action == GLFW_PRESS);
    }

    void Mouse(GLFWwindow* handle, int button, int action, int)
    {
        double x = 0, y = 0;
        glfwGetCursorPos(handle, &x, &y);
        Motion(handle, x, y);
        if (game)
        {
            // Preserve the gameplay mouse numbering used before this migration.
            const int gameplayButton = button == GLFW_MOUSE_BUTTON_LEFT     ? 0
                                       : button == GLFW_MOUSE_BUTTON_MIDDLE ? 1
                                                                            : 2;
            if (button <= GLFW_MOUSE_BUTTON_MIDDLE)
                game->Mouse(gameplayButton, action == GLFW_PRESS);
        }
    }

    void Focus(GLFWwindow*, int)
    {
        if (game)
            game->ClearInput();
        previousFrame = nextFrame = FrameClock::now();
    }

    void Iconify(GLFWwindow* handle, int)
    {
        int width = 0, height = 0;
        glfwGetFramebufferSize(handle, &width, &height);
        Resize(handle, width, height);
        Focus(handle, 0);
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
            glfwWaitEventsTimeout(.01);
            return;
        }
        // Swap interval paces supported displays. Otherwise wait only the remainder of 16.67 ms.
        if (!synchronizedSwap && FrameClock::now() < nextFrame)
        {
            PROFILE_SCOPE("frame.limiter_sleep");
            glfwWaitEventsTimeout(.001);
            return;
        }
        Display();
    }
} // namespace

int main()
{
    GameWindow context(1280, 800, u8"카다쿠 변경 · 오픈월드 RPG / Tab 의뢰 수첩");
    window = context.Handle();
    gameWindow = static_cast<HWND>(context.NativeHandle());
    if (!window)
    {
        MessageBoxW(nullptr, L"창/그래픽 초기화에 실패했습니다. OpenGL 3.3 지원과 드라이버를 확인하십시오.",
                    L"GLFW 초기화 오류", MB_OK | MB_ICONERROR);
        return 1;
    }
    try
    {
        Profiler::Get().Metadata("window.backend", "GLFW 3.4 (static)");
        Profiler::Get().Metadata("gpu_renderer", reinterpret_cast<const char*>(glGetString(GL_RENDERER)));
        Profiler::Get().Metadata("gl_version", reinterpret_cast<const char*>(glGetString(GL_VERSION)));
        renderer.reset(new Renderer(1280, 800));
        if (!renderer->IsInitialized())
        {
            MessageBoxW(gameWindow,
                        L"렌더러 초기화 실패: 콘솔과 실행 파일 옆 Resource·Assets/Fonts 폴더를 확인하십시오.",
                        L"렌더링 초기화 오류", MB_OK | MB_ICONERROR);
            Close();
            return 1;
        }
        game.reset(new GameSession(*renderer));
        monitor.reset(new WorldMonitor());
        glfwSetFramebufferSizeCallback(window, Resize);
        glfwSetKeyCallback(window, Key);
        glfwSetMouseButtonCallback(window, Mouse);
        glfwSetCursorPosCallback(window, Motion);
        glfwSetWindowFocusCallback(window, Focus);
        glfwSetWindowIconifyCallback(window, Iconify);
        glfwSetWindowRefreshCallback(window,
                                     [](GLFWwindow*)
                                     {
                                         nextFrame = FrameClock::now();
                                     });
        int width = 0, height = 0;
        glfwGetFramebufferSize(window, &width, &height);
        Resize(window, width, height);
        // glfwSwapInterval has no success return. Query the same WGL extension as
        // before, retaining the software limiter if synchronized swapping is unavailable.
        glfwSwapInterval(1);
        using GetSwapInterval = int(WINAPI*)();
        const auto getSwapInterval = reinterpret_cast<GetSwapInterval>(glfwGetProcAddress("wglGetSwapIntervalEXT"));
        synchronizedSwap = getSwapInterval && getSwapInterval() == 1;
        Profiler::Get().Metadata("vsync_requested", "true");
        Profiler::Get().Metadata("vsync_confirmed", synchronizedSwap ? "true" : "false");
        TimerResolution timerResolution;
        OpenWorldMonitor();
        previousFrame = nextFrame = FrameClock::now();
        while (!glfwWindowShouldClose(window))
        {
            glfwPollEvents();
            if (glfwWindowShouldClose(window))
                break;
            ScheduleFrame();
        }
        // Destroy GPU resources and the monitor worker while the context is current.
        Close();
    }
    catch (const std::exception& error)
    {
        std::cerr << "Game initialization/runtime error: " << error.what() << '\n';
        Close();
        return 1;
    }
    return 0;
}
