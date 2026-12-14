#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <string>
#include <vector>
#include <map>
#include <chrono>
#include <memory>
#include "Dependencies/glew.h"

struct Vec2
{
    float x, y;

    Vec2(float X = 0, float Y = 0) : x(X), y(Y)
    {
    }

    Vec2 operator+(Vec2 b) const
    {
        return Vec2(x + b.x, y + b.y);
    }

    Vec2 operator-(Vec2 b) const
    {
        return Vec2(x - b.x, y - b.y);
    }

    Vec2 operator*(float s) const
    {
        return Vec2(x * s, y * s);
    }
};

// Orthographic camera zoom, shared by drawing, picking and visibility checks.
namespace CameraView
{
    inline float Scale()
    {
        return .75f;
    }

    inline Vec2 ToScreen(Vec2 p)
    {
        return Vec2(640, 435) + (p - Vec2(640, 435)) * Scale();
    }

    inline Vec2 FromScreen(Vec2 p)
    {
        return Vec2(640, 435) + (p - Vec2(640, 435)) * (1.f / Scale());
    }
} // namespace CameraView

struct Color
{
    float r, g, b, a;

    Color(float R = 1, float G = 1, float B = 1, float A = 1) : r(R), g(G), b(B), a(A)
    {
    }

    Color Shade(float s) const
    {
        return Color(r * s, g * s, b * s, a);
    }
};

struct ResourceBounds
{
    Vec2 minimum, maximum;
    float height = 0;
};

struct ResourcePose
{
    float units = 48, yaw = 0, height = 0, seconds = 0, movement = 1, wind = 0;
    Vec2 stretch = {1, 1};
    Color tint;
    const char* clip = nullptr;
    bool shadow = true, loop = true;
};

class ResourceMeshes;
class WindowsFont;

// Screen-space renderer. All coordinates use a letterboxed 1280 x 800 canvas.
class Renderer
{
  public:
    struct ModelVertex
    {
        Vec2 position;
        Color color;
        float motion = 0;
        float phase = 0;
    };

    void Model(const std::vector<ModelVertex>& mesh, Vec2 origin, float mirror, float movement, Color tint = Color(),
               float scale = 1, int surface = 0);
    void Mesh(const std::string& name, Vec2 origin, const ResourcePose& pose = ResourcePose());
    ResourceBounds MeshBounds(const std::string& name) const;

    Renderer(int width, int height);
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    bool IsInitialized() const
    {
        return program != 0 && vao != 0 && vbo != 0 && targetsReady && resourcesReady;
    }

    void Resize(int width, int height);
    Vec2 MousePosition(int x, int y) const;
    void Begin();
    void Composite(float time, float injury = 0);
    void End();

    unsigned int LastFrameDrawCalls() const
    {
        return lastFrameDrawCalls;
    }

    void DrawFrameStats(Vec2 origin = {850, 208});
    void Triangle(Vec2 a, Vec2 b, Vec2 c, Color color);
    void Quad(Vec2 a, Vec2 b, Vec2 c, Vec2 d, Color color);
    void Rect(float x, float y, float width, float height, Color color);
    void Line(Vec2 a, Vec2 b, float width, Color color);
    void Ellipse(Vec2 center, float rx, float ry, Color color);
    void SoftEllipse(Vec2 center, float rx, float ry, Color color);
    void MaterialQuad(Vec2 a, Vec2 b, Vec2 c, Vec2 d, Vec2 uvA, Vec2 uvB, Vec2 uvC, Vec2 uvD, int material, Color tint);
    void Sprite(GLuint texture, Vec2 topLeft, Vec2 size, int column, int row, int columns, int rows,
                Color tint = Color());
    void SpriteShadow(GLuint texture, Vec2 ground, float width, float length, int column, int row, int columns,
                      int rows, float opacity);
    GLuint LoadTexture(const std::wstring& filename);
    void SetTime(float time);
    void SetScreenOffset(Vec2 offset);
    void SetWorldView(bool enabled);
    void Text(float x, float y, const std::wstring& value, Color color = Color(), float scale = 1);
    void DrawSolidRect(float x, float y, float z, float size, float r, float g, float b, float a);

  private:
    struct Vertex
    {
        float x, y, r, g, b, a, u, v;
        float localX = 0, localY = 0;
        float mode = 0, material = 0;
        float textureSlot = 0;
    };

    struct TextImage
    {
        GLuint id = 0;
        int width = 0, height = 0;
        unsigned long long lastUsed = 0;
    };

    GLuint program = 0, vao = 0, vbo = 0;
    std::unique_ptr<ResourceMeshes> resourceMeshes;
    std::unique_ptr<WindowsFont> textFont;
    bool resourcesReady = false;
    GLuint postProgram = 0, sceneFbo = 0, sceneColor = 0, sceneDepth = 0, resolveFbo = 0, sceneTexture = 0;
    GLuint bloomFbo[2] = {}, bloomTexture[2] = {};
    bool targetsReady = false, worldPass = true;
    std::vector<GLuint> ownedTextures;
    std::map<std::wstring, GLuint> textureCache;

    struct GpuFrame
    {
        GLuint queries[4] = {};
        unsigned long long frame = 0;
        bool pending = false;
    };

    GpuFrame gpuFrames[8];
    int activeGpuFrame = -1;
    void BeginGpuProfile();
    void GpuMarker(int marker);
    std::map<GLuint, std::vector<float>> atlasRowEdges;
    GLint clockLocation = -1;
    GLint screenOffsetLocation = -1;

    struct PostLocations
    {
        GLint source = -1, bloom = -1, effect = -1, direction = -1, clock = -1, injury = -1;
    } postLocations;

    GLuint batchTextures[8] = {};
    int batchTextureCount = 0, batchTextureSlot = 0;
    Vec2 screenOffset;
    bool worldView = false;
    int batchMode = 0, batchMaterial = 0;
    unsigned long long textClock = 0;
    unsigned int frameDrawCalls = 0, lastFrameDrawCalls = 0;
    bool hasCompletedFrame = false;
    std::chrono::steady_clock::time_point frameStarted;
    double sampleSeconds = 0, slowestFrameMs = 0;
    unsigned int sampledFrames = 0;
    std::wstring frameTimingText = L"프레임 측정 중...";
    int viewportX = 0, viewportY = 0, viewportW = 1280, viewportH = 800, windowH = 800;
    std::vector<Vertex> vertices;
    size_t stampedVertices = 0;
    std::map<std::wstring, TextImage> textCache;
    void Flush();
    void StampVertices();
    void SubmitTriangles(GLsizei count, GLint first = 0);
    void SelectBatch(GLuint texture = 0, int mode = 0, int material = 0);
    bool CreateTargets();
    void Fullscreen(GLuint source, GLuint bloom, int effect, Vec2 direction, float time, float injury);
    TextImage CreateText(const std::wstring& value);
};
