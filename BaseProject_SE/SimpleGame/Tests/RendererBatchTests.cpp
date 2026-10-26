// Hidden OpenGL integration check: batched draws must match individual submissions.
#include "../Renderer.h"
#include "../Dependencies/freeglut.h"
#include <algorithm>
#include <cstdlib>
#include <iostream>

int main(int argc, char** argv)
{
    glutInit(&argc, argv);
    glutInitDisplayMode(GLUT_RGBA | GLUT_DOUBLE);
    glutInitWindowSize(1280, 800);
    glutInitContextVersion(3, 3);
    glutInitContextProfile(GLUT_CORE_PROFILE);
    const int window = glutCreateWindow("Renderer regression check");
    glutHideWindow();
    glewExperimental = GL_TRUE;
    if (glewInit() != GLEW_OK)
        return EXIT_FAILURE;
    while (glGetError() != GL_NO_ERROR)
    {
    }

    int result = EXIT_SUCCESS;
    {
        Renderer renderer(1280, 800);
        if (!renderer.IsInitialized())
            return EXIT_FAILURE;
        const GLuint atlas = renderer.LoadTexture(L"titus-deathwatch-walk.png");
        const GLuint environment = renderer.LoadTexture(L"kadaku-environment.png");
        const GLuint enemy = renderer.LoadTexture(L"tyranids-walk.png");
        if (!atlas || !environment || !enemy)
            return EXIT_FAILURE;
        const std::vector<Renderer::ModelVertex> mesh = {{{0, 0}, {.3f, .5f, .8f, 1}, 2, 0},
                                                         {{90, 0}, {.6f, .7f, .9f, 1}, 2, 0},
                                                         {{45, -100}, {.5f, .6f, .8f, 1}, 2, 0}};
        auto draw = [&](bool separate)
        {
            renderer.Begin();
            renderer.SetTime(1.25f);
            auto boundary = [&]()
            {
                if (separate)
                    renderer.SetTime(1.25f);
            };
            for (int i = 0; i < 120; ++i)
            {
                const Vec2 a(20.f + (i % 12) * 98, 30.f + (i / 12) * 65);
                renderer.MaterialQuad(a, a + Vec2(120, 0), a + Vec2(120, 90), a + Vec2(0, 90), a, a + Vec2(120, 0),
                                      a + Vec2(120, 90), a + Vec2(0, 90), i % 11, {.7f, .8f, .9f, .85f});
                boundary();
                renderer.SoftEllipse(a + Vec2(40, 35), 50, 25, {0, 0, 0, .3f});
                boundary();
                renderer.Model(mesh, a + Vec2(10, 60), 1, 1, Color(), .5f, i % 4);
                boundary();
            }
            renderer.Sprite(atlas, {550, 300}, {180, 180}, 0, 0, 8, 8);
            boundary();
            renderer.Sprite(environment, {450, 320}, {180, 180}, 0, 0, 4, 2);
            boundary();
            renderer.Sprite(enemy, {510, 380}, {-140, 140}, 0, 0, 4, 3);
            boundary();
            ResourcePose pose;
            pose.seconds = 1.25f;
            pose.clip = "H_Walk";
            pose.movement = .65f;
            renderer.Mesh("NPC_Medic", {300, 480}, pose);
            boundary();
            renderer.Mesh("Facility_Workshop", {930, 620});
            boundary();
            renderer.MaterialQuad({330, 330}, {380, 350}, {380, 440}, {330, 420}, {0, 0}, {1, 0}, {1, 1}, {0, 1}, 11,
                                  Color(.3f, 1, 1, .7f));
            boundary();
            renderer.Composite(1.25f);
            renderer.Text(20, 20, L"품질 보존 검사", Color(), 1);
            for (int i = 0; i < 20; ++i)
            {
                renderer.Text(30.f + i * 30, 70, L"검사 " + std::to_wstring(i), Color(1, 1, 1, .7f), .6f);
                boundary();
                renderer.Rect(45.f + i * 30, 80, 20, 20, {.1f, .5f, .6f, .35f});
                boundary();
            }
            renderer.End();
            std::vector<unsigned char> pixels(1280 * 800 * 4);
            glReadBuffer(GL_BACK);
            glReadPixels(0, 0, 1280, 800, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
            return pixels;
        };
        draw(false); // Warm the text cache before comparing texture-slot overflow behavior.
        const auto reference = draw(true);
        const unsigned int referenceCalls = renderer.LastFrameDrawCalls();
        const auto batched = draw(false);
        const unsigned int batchedCalls = renderer.LastFrameDrawCalls();
        int maximumDifference = 0;
        for (size_t i = 0; i < reference.size(); ++i)
            maximumDifference = std::max(maximumDifference, std::abs(int(reference[i]) - int(batched[i])));
        const GLenum error = glGetError();
        std::cout << "Separate calls: " << referenceCalls << ", batched calls: " << batchedCalls
                  << ", max pixel difference: " << maximumDifference << ", GL error: " << error << '\n';
        if (maximumDifference > 2 || batchedCalls >= referenceCalls || error != GL_NO_ERROR)
            result = EXIT_FAILURE;
    }
    glutDestroyWindow(window);
    return result;
}
