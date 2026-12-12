#include "../LevelOneGame.h"
#include "../Profiler.h"
#include "GameplayContractTests.h"
#include "../GameWindow.h"
#include <windows.h>
#include <algorithm>
#include <chrono>
#include <fstream>
#include <iostream>

using Clock = std::chrono::steady_clock;

double Milliseconds(Clock::time_point start)
{
    return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}

void Capture(const std::string& path)
{
    std::vector<unsigned char> pixels(1280 * 800 * 4);
    glReadBuffer(GL_BACK);
    glReadPixels(0, 0, 1280, 800, GL_BGRA, GL_UNSIGNED_BYTE, pixels.data());
    BITMAPFILEHEADER file = {};
    BITMAPINFOHEADER info = {};
    file.bfType = 0x4d42;
    file.bfOffBits = sizeof(file) + sizeof(info);
    file.bfSize = file.bfOffBits + static_cast<DWORD>(pixels.size());
    info.biSize = sizeof(info);
    info.biWidth = 1280;
    info.biHeight = 800;
    info.biPlanes = 1;
    info.biBitCount = 32;
    std::ofstream output(path, std::ios::binary);
    output.write(reinterpret_cast<const char*>(&file), sizeof(file));
    output.write(reinterpret_cast<const char*>(&info), sizeof(info));
    output.write(reinterpret_cast<const char*>(pixels.data()), pixels.size());
}

template <class Game> void Measure(Game& game, Renderer& renderer, const std::string& path)
{
    game.Key(13, true);
    game.Key(13, false);
    std::vector<double> update, draw, gpu, total;
    GLuint query = 0;
    glGenQueries(1, &query);
    const bool stress = path.find("stress") != std::string::npos;
    for (int i = 0; i < (stress ? 240 : 150); ++i)
    {
        Profiler::Get().BeginFrame();
        if (stress)
        {
            const unsigned char directions[] = {'w', 'd', 's', 'a'};
            for (int k = 0; k < 4; ++k)
                game.Key(directions[k], (i / 60) % 4 == k);
            game.Mouse(0, true);
            game.Key('r', i % 100 == 0);
            game.Key(' ', i % 90 == 0);
            game.Key('g', i == 120);
        }
        const auto begin = Clock::now();
        game.Update(1.f / 60);
        const double updateTime = Milliseconds(begin);
        glBeginQuery(GL_TIME_ELAPSED, query);
        const auto drawing = Clock::now();
        game.Draw();
        const double drawTime = Milliseconds(drawing);
        glEndQuery(GL_TIME_ELAPSED);
        glFinish(); // Benchmark only: collect complete frame cost, never used in gameplay.
        GLuint64 nanoseconds = 0;
        glGetQueryObjectui64v(query, GL_QUERY_RESULT, &nanoseconds);
        Profiler::Get().EndFrame();
        if (i >= 30)
        {
            update.push_back(updateTime);
            draw.push_back(drawTime);
            gpu.push_back(nanoseconds / 1000000.0);
            total.push_back(Milliseconds(begin));
        }
    }
    auto report = [](const char* name, std::vector<double> values)
    {
        std::sort(values.begin(), values.end());
        std::cout << name << " median=" << values[values.size() / 2] << " p95=" << values[values.size() * 95 / 100]
                  << " p99=" << values[values.size() * 99 / 100] << " max=" << values.back() << " ms\n";
    };
    std::cout << path << " calls=" << renderer.LastFrameDrawCalls() << '\n';
    report("update", update);
    report("draw CPU", draw);
    report("GPU", gpu);
    report("frame", total);
    Capture(path + ".bmp");
    glDeleteQueries(1, &query);
}

int main(int argc, char** argv)
{
    const std::string prefix = argc > 1 ? argv[1] : "../x64/Debug/performance";
    GameWindow context(1280, 800, "Performance check", false);
    if (!context.Handle())
        return 1;
    Renderer renderer(1280, 800);
    if (!renderer.IsInitialized())
        return 1;
    Profiler::Get().Metadata("gpu_renderer", reinterpret_cast<const char*>(glGetString(GL_RENDERER)));
    Profiler::Get().Metadata("capture_kind", "hidden_window_fixed_dt_no_present");
    std::cout << "GPU: " << glGetString(GL_RENDERER) << '\n';
    LevelOneGame level(renderer, 73033023);
    Measure(level, renderer, prefix + "-level");
    LevelOneGame alternate(renderer, 9101426);
    Measure(alternate, renderer, prefix + "-alternate");
    GameplayContractTests::PrepareFeedbackCapture(level);
    level.Draw();
    Capture(prefix + "-combat.bmp");
    GameplayContractTests::PrepareTacticalCapture(level);
    level.Draw();
    Capture(prefix + "-tactical.bmp");
    GameplayContractTests::PrepareDefenseCapture(level);
    Measure(level, renderer, prefix + "-relay-defense");
    GameplayContractTests::VerifyRelayDefense(level);
    GameplayContractTests::VerifyRelayDefense(alternate);
    GameplayContractTests::VerifyOperation(level);
    GameplayContractTests::Verify(level);
    GameplayContractTests::Verify(alternate);
    GameplayContractTests::VerifyVillage(renderer);
    GameplayContractTests::VerifyPersistence(renderer);
    LevelOneGame village(renderer, 401021, MakeVillageDefinition());
    Measure(village, renderer, prefix + "-village");
    GameplayContractTests::PrepareMapCapture(village);
    village.Draw();
    Capture(prefix + "-local-map.bmp");
    village.Key(27, true);
    village.Key(27, false);
    GameplayContractTests::PrepareOperationCapture(village);
    village.Draw();
    Capture(prefix + "-operation.bmp");
    std::cout << "Shared gameplay contract: passed on two open-world seeds\n";
    return glGetError() == GL_NO_ERROR ? 0 : 1;
}
