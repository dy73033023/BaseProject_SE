#include "stdafx.h"
#include "Profiler.h"
#define NOMINMAX
#include <windows.h>
#include <wincodec.h>
#include "Renderer.h"
#include "RenderShaders.h"
#include "ResourceMeshes.h"
#include "WindowsFont.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iostream>
#include <cwchar>
#include <fstream>

#pragma comment(lib, "opengl32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "ole32.lib")

void Renderer::Model(const std::vector<ModelVertex>& mesh, Vec2 origin, float mirror, float movement, Color tint,
                     float scale, int surface)
{
    PROFILE_COUNT("render.model_request_count", 1);
    SelectBatch(0, 4, surface);
    for (const ModelVertex& vertex : mesh)
    {
        vertices.push_back({origin.x + vertex.position.x * mirror * scale, origin.y + vertex.position.y * scale,
                            vertex.color.r * tint.r, vertex.color.g * tint.g, vertex.color.b * tint.b,
                            vertex.color.a * tint.a, vertex.motion * movement * scale, vertex.phase, vertex.position.x,
                            vertex.position.y});
    }
}

namespace
{
    GLuint Shader(GLenum type, const char* source)
    {
        GLuint shader = glCreateShader(type);
        if (!shader)
            return 0;
        glShaderSource(shader, 1, &source, nullptr);
        glCompileShader(shader);
        GLint ok = 0;
        glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
        if (!ok)
        {
            char log[2048] = {};
            glGetShaderInfoLog(shader, 2048, nullptr, log);
            std::cerr << log << std::endl;
            glDeleteShader(shader);
            return 0;
        }
        return shader;
    }

    GLuint Link(const char* vertex, const char* fragment)
    {
        GLuint v = Shader(GL_VERTEX_SHADER, vertex), f = Shader(GL_FRAGMENT_SHADER, fragment);
        if (!v || !f)
        {
            if (v)
                glDeleteShader(v);
            if (f)
                glDeleteShader(f);
            return 0;
        }
        GLuint p = glCreateProgram();
        glAttachShader(p, v);
        glAttachShader(p, f);
        glLinkProgram(p);
        glDeleteShader(v);
        glDeleteShader(f);
        GLint ok = 0;
        glGetProgramiv(p, GL_LINK_STATUS, &ok);
        if (!ok)
        {
            char log[2048] = {};
            glGetProgramInfoLog(p, 2048, nullptr, log);
            std::cerr << log;
            glDeleteProgram(p);
            return 0;
        }
        return p;
    }
} // namespace

Renderer::Renderer(int width, int height)
{
    textFont.reset(new WindowsFont());
    if (!textFont->Ready())
        return;
    // Embedded shaders make launching the executable independent of its working directory.
    const char* vs = RenderShaders::SceneVertex;
    const char* fs = RenderShaders::SceneFragment;
    GLuint v = Shader(GL_VERTEX_SHADER, vs), f = Shader(GL_FRAGMENT_SHADER, fs);
    if (!v || !f)
    {
        if (v)
            glDeleteShader(v);
        if (f)
            glDeleteShader(f);
        return;
    }
    program = glCreateProgram();
    glAttachShader(program, v);
    glAttachShader(program, f);
    glLinkProgram(program);
    glDeleteShader(v);
    glDeleteShader(f);
    GLint ok = 0;
    glGetProgramiv(program, GL_LINK_STATUS, &ok);
    if (!ok)
    {
        char log[2048] = {};
        glGetProgramInfoLog(program, 2048, nullptr, log);
        std::cerr << log;
        glDeleteProgram(program);
        program = 0;
        return;
    }
    clockLocation = glGetUniformLocation(program, "clock");
    screenOffsetLocation = glGetUniformLocation(program, "screenOffset");
    glUseProgram(program);
    const GLint textureUnits[] = {0, 1, 2, 3, 4, 5, 6, 7};
    glUniform1iv(glGetUniformLocation(program, "images[0]"), 8, textureUnits);
    glGenVertexArrays(1, &vao);
    glGenBuffers(1, &vbo);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, r));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, u));
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, localX));
    glEnableVertexAttribArray(4);
    glVertexAttribPointer(4, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, mode));
    postProgram = Link(RenderShaders::PostVertex, RenderShaders::PostFragment);
    if (postProgram)
    {
        postLocations.source = glGetUniformLocation(postProgram, "source");
        postLocations.bloom = glGetUniformLocation(postProgram, "bloom");
        postLocations.effect = glGetUniformLocation(postProgram, "effect");
        postLocations.direction = glGetUniformLocation(postProgram, "direction");
        postLocations.clock = glGetUniformLocation(postProgram, "clock");
        postLocations.injury = glGetUniformLocation(postProgram, "injury");
    }
    vertices.reserve(65536);
    Resize(width, height);
    targetsReady = postProgram && CreateTargets();
    wchar_t executable[32768] = {};
    GetModuleFileNameW(nullptr, executable, 32768);
    std::wstring base(executable);
    base = base.substr(0, base.find_last_of(L"\\/") + 1);
    const std::wstring directories[] = {base + L"Resource\\LowPoly_Blender_Kit\\",
                                        L"..\\Resource\\LowPoly_Blender_Kit\\",
                                        L"BaseProject_SE\\Resource\\LowPoly_Blender_Kit\\",
                                        L"BaseProject_SE\\BaseProject_SE\\Resource\\LowPoly_Blender_Kit\\"};
    for (const auto& directory : directories)
    {
        if (std::ifstream(directory + L"Runtime\\meshes.bin", std::ios::binary).good())
        {
            resourceMeshes.reset(new ResourceMeshes(directory));
            resourcesReady = resourceMeshes->Ready();
            break;
        }
    }
    if (!resourcesReady)
        std::cerr << "Resource cache unavailable. PrepareResourceMeshes.py and copied Resource folder are required.\n";
}

Renderer::~Renderer()
{
    resourceMeshes.reset();
    for (auto& frame : gpuFrames)
        if (frame.queries[0])
            glDeleteQueries(4, frame.queries);
    for (const auto& entry : textCache)
        glDeleteTextures(1, &entry.second.id);
    for (GLuint texture : ownedTextures)
        glDeleteTextures(1, &texture);
    glDeleteTextures(1, &sceneTexture);
    glDeleteTextures(2, bloomTexture);
    glDeleteFramebuffers(1, &sceneFbo);
    glDeleteFramebuffers(1, &resolveFbo);
    glDeleteFramebuffers(2, bloomFbo);
    glDeleteRenderbuffers(1, &sceneColor);
    glDeleteRenderbuffers(1, &sceneDepth);
    if (postProgram)
        glDeleteProgram(postProgram);
    if (vbo)
        glDeleteBuffers(1, &vbo);
    if (vao)
        glDeleteVertexArrays(1, &vao);
    if (program)
        glDeleteProgram(program);
}

void Renderer::Resize(int w, int h)
{
    w = std::max(w, 1);
    h = std::max(h, 1);
    windowH = h;
    float scale = std::min(w / 1280.f, h / 800.f);
    viewportW = std::max(1, int(1280 * scale));
    viewportH = std::max(1, int(800 * scale));
    viewportX = (w - viewportW) / 2;
    viewportY = (h - viewportH) / 2;
}

Vec2 Renderer::MousePosition(int x, int y) const
{
    return Vec2((x - viewportX) * 1280.f / viewportW, (y - (windowH - viewportY - viewportH)) * 800.f / viewportH);
}

void Renderer::Begin()
{
    if (resourceMeshes)
        resourceMeshes->InvalidateBindings();
    PROFILE_SCOPE("render.begin");
    BeginGpuProfile();
    const auto now = std::chrono::steady_clock::now();
    if (hasCompletedFrame)
    {
        const double seconds = std::chrono::duration<double>(now - frameStarted).count();
        sampleSeconds += seconds;
        slowestFrameMs = std::max(slowestFrameMs, seconds * 1000);
        ++sampledFrames;
        if (sampleSeconds >= .5)
        {
            wchar_t text[128] = {};
            std::swprintf(text, 128, L"FPS %.0f · 평균 %.1fms · 최대 %.1fms", sampledFrames / sampleSeconds,
                          sampleSeconds * 1000 / sampledFrames, slowestFrameMs);
            frameTimingText = text;
            sampleSeconds = slowestFrameMs = 0;
            sampledFrames = 0;
        }
    }
    frameStarted = now;
    frameDrawCalls = 0;
    vertices.clear();
    stampedVertices = 0;
    worldPass = true;
    batchTextureCount = batchTextureSlot = 0;
    batchMode = batchMaterial = 0;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glClearColor(.012f, .020f, .024f, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glBindFramebuffer(GL_FRAMEBUFFER, sceneFbo);
    glViewport(0, 0, 1280, 800);
    glDepthMask(GL_TRUE);
    glStencilMask(0xff);
    glClearDepth(1);
    glClearStencil(0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    glEnable(GL_MULTISAMPLE);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

void Renderer::End()
{
    PROFILE_SCOPE("render.end");
    if (worldPass)
        Composite(0);
    Flush();

    // Capture after the final UI batch, including the statistics overlay itself.
    GpuMarker(3);
    if (activeGpuFrame >= 0)
    {
        gpuFrames[activeGpuFrame].pending = true;
        activeGpuFrame = -1;
    }
    lastFrameDrawCalls = frameDrawCalls;
    hasCompletedFrame = true;
}

void Renderer::DrawFrameStats(Vec2 origin)
{
    const std::wstring count = hasCompletedFrame ? std::to_wstring(LastFrameDrawCalls()) : L"--";
    Rect(origin.x, origin.y, 400, 58, {.02f, .035f, .04f, .88f});
    Rect(origin.x, origin.y, 3, 58, {.93f, .71f, .35f, 1});
    Text(origin.x + 12, origin.y + 6, L"직전 프레임 Draw Call: " + count, {.85f, .88f, .83f, 1}, .64f);
    Text(origin.x + 12, origin.y + 30, frameTimingText, {.75f, .83f, .8f, 1}, .64f);
}

void Renderer::SubmitTriangles(GLsizei count, GLint first)
{
    if (count <= 0)
        return;

    // Count actual submissions, not the primitives accumulated in a batch.
    PROFILE_COUNT("render.draw_call_count", 1);
    PROFILE_COUNT("render.submitted_vertex_count", count);
    glDrawArrays(GL_TRIANGLES, first, count);
    ++frameDrawCalls;
}

ResourceBounds Renderer::MeshBounds(const std::string& name) const
{
    return resourceMeshes ? resourceMeshes->Bounds(name) : ResourceBounds{};
}

void Renderer::Mesh(const std::string& name, Vec2 origin, const ResourcePose& pose)
{
    if (!resourceMeshes)
        return;
    Flush();
    resourceMeshes->Draw(name, origin, pose, screenOffset, worldView ? CameraView::Scale() : 1.f,
                         [this](GLsizei count, GLint first)
                         {
                             SubmitTriangles(count, first);
                         });
}

void Renderer::SelectBatch(GLuint texture, int mode, int material)
{
    StampVertices();
    // Keep painter order across up to eight atlas/text textures.
    if (vertices.size() > 65536)
    {
        PROFILE_COUNT("render.vertex_limit_flush_count", 1);
        Flush();
    }
    batchTextureSlot = 0;
    if (texture)
    {
        while (batchTextureSlot < batchTextureCount && batchTextures[batchTextureSlot] != texture)
            ++batchTextureSlot;
        if (batchTextureSlot == 8)
        {
            PROFILE_COUNT("render.texture_limit_flush_count", 1);
            Flush();
            batchTextureSlot = 0;
        }
        if (batchTextureSlot == batchTextureCount)
            batchTextures[batchTextureCount++] = texture;
    }
    batchMode = mode;
    batchMaterial = material;
}

void Renderer::SetWorldView(bool enabled)
{
    if (worldView == enabled)
        return;
    Flush();
    worldView = enabled;
}

void Renderer::StampVertices()
{
    for (; stampedVertices < vertices.size(); ++stampedVertices)
    {
        if (worldView)
        {
            const Vec2 p = CameraView::ToScreen({vertices[stampedVertices].x, vertices[stampedVertices].y});
            vertices[stampedVertices].x = p.x;
            vertices[stampedVertices].y = p.y;
        }
        vertices[stampedVertices].mode = static_cast<float>(batchMode);
        vertices[stampedVertices].material = static_cast<float>(batchMaterial);
        vertices[stampedVertices].textureSlot = static_cast<float>(batchTextureSlot);
    }
}

void Renderer::Flush()
{
    PROFILE_SCOPE("render.batch_upload");
    if (vertices.empty())
        return;
    StampVertices();
    if (resourceMeshes)
        resourceMeshes->InvalidateBindings();
    glUseProgram(program);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    PROFILE_COUNT("render.upload_bytes", vertices.size() * sizeof(Vertex));
    glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(Vertex), vertices.data(), GL_STREAM_DRAW);
    for (int slot = 0; slot < batchTextureCount; ++slot)
    {
        glActiveTexture(GL_TEXTURE0 + slot);
        glBindTexture(GL_TEXTURE_2D, batchTextures[slot]);
    }
    glActiveTexture(GL_TEXTURE0);
    SubmitTriangles(static_cast<GLsizei>(vertices.size()));
    vertices.clear();
    stampedVertices = 0;
    batchTextureCount = 0;
}

void Renderer::Triangle(Vec2 a, Vec2 b, Vec2 c, Color k)
{
    SelectBatch();
    for (Vec2 p : {a, b, c})
        vertices.push_back({p.x, p.y, k.r, k.g, k.b, k.a, 0, 0});
}

void Renderer::Quad(Vec2 a, Vec2 b, Vec2 c, Vec2 d, Color k)
{
    Triangle(a, b, c, k);
    Triangle(a, c, d, k);
}

void Renderer::Rect(float x, float y, float w, float h, Color k)
{
    Quad({x, y}, {x + w, y}, {x + w, y + h}, {x, y + h}, k);
}

void Renderer::Line(Vec2 a, Vec2 b, float width, Color k)
{
    Vec2 d = b - a;
    float length = std::sqrt(d.x * d.x + d.y * d.y);
    if (length < .001f)
        return;
    Vec2 n(-d.y / length * width * .5f, d.x / length * width * .5f);
    Quad(a + n, b + n, b - n, a - n, k);
}

void Renderer::Ellipse(Vec2 p, float rx, float ry, Color k)
{
    for (int i = 0; i < 24; ++i)
    {
        float a = i * 6.2831853f / 24, b = (i + 1) * 6.2831853f / 24;
        Triangle(p, p + Vec2(std::cos(a) * rx, std::sin(a) * ry), p + Vec2(std::cos(b) * rx, std::sin(b) * ry), k);
    }
}

Renderer::TextImage Renderer::CreateText(const std::wstring& value)
{
    PROFILE_SCOPE("text.rasterize_upload");
    TextImage result;
    HDC dc = CreateCompatibleDC(nullptr);
    if (!dc)
        return result;
    HFONT font = static_cast<HFONT>(textFont->Handle());
    HGDIOBJ oldFont = font ? SelectObject(dc, font) : nullptr;
    SIZE size = {};
    GetTextExtentPoint32W(dc, value.c_str(), static_cast<int>(value.size()), &size);
    result.width = std::max(1, static_cast<int>(size.cx + 4));
    result.height = 30;
    BITMAPINFO info = {};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = result.width;
    info.bmiHeader.biHeight = -result.height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    void* pixels = nullptr;
    HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &pixels, nullptr, 0);
    if (bitmap && pixels)
    {
        HGDIOBJ oldBitmap = SelectObject(dc, bitmap);
        PatBlt(dc, 0, 0, result.width, result.height, BLACKNESS);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(255, 255, 255));
        TextOutW(dc, 1, 1, value.c_str(), static_cast<int>(value.size()));
        GdiFlush();
        std::vector<unsigned char> alpha(result.width * result.height);
        const unsigned char* bgra = static_cast<unsigned char*>(pixels);
        for (size_t i = 0; i < alpha.size(); ++i)
            alpha[i] = bgra[i * 4];
        glGenTextures(1, &result.id);
        glBindTexture(GL_TEXTURE_2D, result.id);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, result.width, result.height, 0, GL_RED, GL_UNSIGNED_BYTE, alpha.data());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        SelectObject(dc, oldBitmap);
        DeleteObject(bitmap);
    }
    if (oldFont)
        SelectObject(dc, oldFont);
    DeleteDC(dc);
    return result;
}

void Renderer::Text(float x, float y, const std::wstring& value, Color k, float scale)
{
    PROFILE_COUNT("render.text_request_count", 1);
    if (value.empty())
        return;
    auto it = textCache.find(value);
    PROFILE_COUNT("text.request_count", 1);
    if (it == textCache.end())
    {
        PROFILE_COUNT("text.cache_miss_count", 1);
        Flush(); // A cache eviction must never delete a texture still referenced by a pending batch.
        // Dynamic timers must not grow the cache indefinitely during long sessions.
        if (textCache.size() >= 256)
        {
            auto oldest = std::min_element(textCache.begin(), textCache.end(),
                                           [](const auto& a, const auto& b)
                                           {
                                               return a.second.lastUsed < b.second.lastUsed;
                                           });
            glDeleteTextures(1, &oldest->second.id);
            PROFILE_COUNT("text.eviction_count", 1);
            textCache.erase(oldest);
        }
        it = textCache.emplace(value, CreateText(value)).first;
    }
    it->second.lastUsed = ++textClock;
    const TextImage& t = it->second;
    if (!t.id)
        return;
    SelectBatch(t.id, 1);
    float w = t.width * scale, h = t.height * scale;
    vertices.insert(vertices.end(), {{x, y, k.r, k.g, k.b, k.a, 0, 0},
                                     {x + w, y, k.r, k.g, k.b, k.a, 1, 0},
                                     {x + w, y + h, k.r, k.g, k.b, k.a, 1, 1},
                                     {x, y, k.r, k.g, k.b, k.a, 0, 0},
                                     {x + w, y + h, k.r, k.g, k.b, k.a, 1, 1},
                                     {x, y + h, k.r, k.g, k.b, k.a, 0, 1}});
}

void Renderer::DrawSolidRect(float x, float y, float, float size, float r, float g, float b, float a)
{
    Rect(640 + x - size / 2, 400 - y - size / 2, size, size, {r, g, b, a});
}

bool Renderer::CreateTargets()
{
    PROFILE_SCOPE("render.create_targets");
    glGenFramebuffers(1, &sceneFbo);
    glBindFramebuffer(GL_FRAMEBUFFER, sceneFbo);
    glGenRenderbuffers(1, &sceneColor);
    glBindRenderbuffer(GL_RENDERBUFFER, sceneColor);
    GLint samples = 1;
    glGetIntegerv(GL_MAX_SAMPLES, &samples);
    samples = std::min(samples, 4);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_RGBA16F, 1280, 800);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, sceneColor);
    glGenRenderbuffers(1, &sceneDepth);
    glBindRenderbuffer(GL_RENDERBUFFER, sceneDepth);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_DEPTH24_STENCIL8, 1280, 800);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, sceneDepth);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        return false;
    auto target = [](GLuint& fbo, GLuint& texture, int w, int h)
    {
        glGenTextures(1, &texture);
        glBindTexture(GL_TEXTURE_2D, texture);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, w, h, 0, GL_RGBA, GL_FLOAT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glGenFramebuffers(1, &fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
        return glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    };
    bool ok = target(resolveFbo, sceneTexture, 1280, 800);
    for (int i = 0; i < 2; ++i)
        ok = target(bloomFbo[i], bloomTexture[i], 320, 200) && ok;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    return ok;
}

void Renderer::SetTime(float time)
{
    if (resourceMeshes)
        resourceMeshes->InvalidateBindings();
    Flush();
    glUseProgram(program);
    glUniform1f(clockLocation, time);
}

void Renderer::SetScreenOffset(Vec2 offset)
{
    if (screenOffset.x == offset.x && screenOffset.y == offset.y)
        return;
    Flush();
    screenOffset = offset;
    if (resourceMeshes)
        resourceMeshes->InvalidateBindings();
    glUseProgram(program);
    glUniform2f(screenOffsetLocation, offset.x, offset.y);
}

void Renderer::Fullscreen(GLuint source, GLuint bloom, int effect, Vec2 direction, float time, float injury)
{
    if (resourceMeshes)
        resourceMeshes->InvalidateBindings();
    PROFILE_SCOPE("render.postprocess_pass");
    glUseProgram(postProgram);
    glBindVertexArray(vao);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, source);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, bloom);
    glUniform1i(postLocations.source, 0);
    glUniform1i(postLocations.bloom, 1);
    glUniform1i(postLocations.effect, effect);
    glUniform2f(postLocations.direction, direction.x, direction.y);
    glUniform1f(postLocations.clock, time);
    glUniform1f(postLocations.injury, injury);
    SubmitTriangles(3);
}

void Renderer::Composite(float time, float injury)
{
    PROFILE_SCOPE("render.postprocess");
    if (!worldPass)
        return;
    Flush();
    GpuMarker(1);
    worldPass = false;
    glBindFramebuffer(GL_READ_FRAMEBUFFER, sceneFbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, resolveFbo);
    glBlitFramebuffer(0, 0, 1280, 800, 0, 0, 1280, 800, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    glDisable(GL_BLEND);
    glViewport(0, 0, 320, 200);
    glBindFramebuffer(GL_FRAMEBUFFER, bloomFbo[0]);
    Fullscreen(sceneTexture, 0, 0, {}, time, 0);
    for (int i = 0; i < 6; ++i)
    {
        int destination = (i + 1) % 2;
        glBindFramebuffer(GL_FRAMEBUFFER, bloomFbo[destination]);
        Fullscreen(bloomTexture[i % 2], 0, 1, i % 2 ? Vec2(0, 1.f / 200) : Vec2(1.f / 320, 0), time, 0);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(viewportX, viewportY, viewportW, viewportH);
    Fullscreen(sceneTexture, bloomTexture[0], 2, {}, time, injury);
    GpuMarker(2);
    glActiveTexture(GL_TEXTURE0);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

void Renderer::SoftEllipse(Vec2 center, float rx, float ry, Color c)
{
    PROFILE_COUNT("render.soft_ellipse_request_count", 1);
    SelectBatch();
    // Smooth vertex alpha, not concentric opaque rings. Used for shadows and emissive light pools.
    const int segments = 48;
    for (int i = 0; i < segments; ++i)
    {
        float a = i * 6.2831853f / segments, b = (i + 1) * 6.2831853f / segments;
        vertices.push_back({center.x, center.y, c.r, c.g, c.b, c.a, 0, 0});
        vertices.push_back({center.x + std::cos(a) * rx, center.y + std::sin(a) * ry, c.r, c.g, c.b, 0, 0, 0});
        vertices.push_back({center.x + std::cos(b) * rx, center.y + std::sin(b) * ry, c.r, c.g, c.b, 0, 0, 0});
    }
}

void Renderer::MaterialQuad(Vec2 a, Vec2 b, Vec2 c, Vec2 d, Vec2 ta, Vec2 tb, Vec2 tc, Vec2 td, int material, Color k)
{
    SelectBatch(0, 3, material);
    const Vec2 points[] = {a, b, c, a, c, d}, uv[] = {ta, tb, tc, ta, tc, td};
    for (int i = 0; i < 6; ++i)
        vertices.push_back({points[i].x, points[i].y, k.r, k.g, k.b, k.a, uv[i].x, uv[i].y});
}

void Renderer::Sprite(GLuint texture, Vec2 p, Vec2 size, int col, int row, int columns, int rows, Color k)
{
    PROFILE_COUNT("render.sprite_request_count", 1);
    if (!texture)
        return;
    SelectBatch(texture, 2);
    // Half-pixel inset at a nominal 2048 atlas suppresses adjacent-cell bleeding.
    float u0 = float(col) / columns + .00025f, v0 = float(row) / rows + .00025f;
    float u1 = float(col + 1) / columns - .00025f, v1 = float(row + 1) / rows - .00025f;
    auto edges = atlasRowEdges.find(texture);
    if (edges != atlasRowEdges.end() && row >= 0 && row + 1 < static_cast<int>(edges->second.size()))
    {
        v0 = edges->second[row] + .00025f;
        v1 = edges->second[row + 1] - .00025f;
    }
    vertices.insert(vertices.end(), {{p.x, p.y, k.r, k.g, k.b, k.a, u0, v0},
                                     {p.x + size.x, p.y, k.r, k.g, k.b, k.a, u1, v0},
                                     {p.x + size.x, p.y + size.y, k.r, k.g, k.b, k.a, u1, v1},
                                     {p.x, p.y, k.r, k.g, k.b, k.a, u0, v0},
                                     {p.x + size.x, p.y + size.y, k.r, k.g, k.b, k.a, u1, v1},
                                     {p.x, p.y + size.y, k.r, k.g, k.b, k.a, u0, v1}});
}

GLuint Renderer::LoadTexture(const std::wstring& filename)
{
    PROFILE_SCOPE("texture.decode_upload");
    const auto cached = textureCache.find(filename);
    if (cached != textureCache.end())
    {
        PROFILE_COUNT("texture.cache_hit_count", 1);
        return cached->second;
    }
    PROFILE_COUNT("texture.cache_miss_count", 1);
    // WIC decodes PNG and preserves straight alpha without a new third-party dependency.
    HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    IWICImagingFactory* factory = nullptr;
    IWICBitmapDecoder* decoder = nullptr;
    IWICBitmapFrameDecode* frame = nullptr;
    IWICFormatConverter* converter = nullptr;
    GLuint texture = 0;
    HRESULT hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory));
    if (SUCCEEDED(hr))
    {
        wchar_t executable[32768] = {};
        GetModuleFileNameW(nullptr, executable, 32768);
        std::wstring path = executable;
        path = path.substr(0, path.find_last_of(L"\\/") + 1) + L"Assets/" + filename;
        hr = factory->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnLoad,
                                                &decoder);
        if (FAILED(hr))
        {
            path = L"Assets/" + filename;
            hr = factory->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnLoad,
                                                    &decoder);
        }
    }
    if (SUCCEEDED(hr))
        hr = decoder->GetFrame(0, &frame);
    if (SUCCEEDED(hr))
        hr = factory->CreateFormatConverter(&converter);
    if (SUCCEEDED(hr))
        hr = converter->Initialize(frame, GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr, 0,
                                   WICBitmapPaletteTypeCustom);
    UINT w = 0, h = 0;
    if (SUCCEEDED(hr))
        hr = converter->GetSize(&w, &h);
    if (SUCCEEDED(hr) && w > 0 && h > 0 && w <= 8192 && h <= 8192)
    {
        std::vector<unsigned char> rgba(static_cast<size_t>(w) * h * 4);
        hr = converter->CopyPixels(nullptr, w * 4, static_cast<UINT>(rgba.size()), rgba.data());
        if (SUCCEEDED(hr))
        {
            glGenTextures(1, &texture);
            glBindTexture(GL_TEXTURE_2D, texture);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
            PROFILE_COUNT("texture.upload_bytes", static_cast<double>(w) * h * 4);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            ownedTextures.push_back(texture);
            // The generated creature atlas has uneven row gutters. Use inspected UV boundaries,
            // preserving the original PNG and avoiding clipped Warrior crests or adjacent sprites.
            if (filename == L"tyranids-walk.png")
                atlasRowEdges[texture] = {0.f, 320.f / 1086.f, 678.f / 1086.f, 1.f};
        }
    }
    if (converter)
        converter->Release();
    if (frame)
        frame->Release();
    if (decoder)
        decoder->Release();
    if (factory)
        factory->Release();
    if (SUCCEEDED(com))
        CoUninitialize();
    if (!texture)
        std::wcerr << L"그래픽 자산을 읽지 못했습니다: " << filename << std::endl;
    if (texture)
        textureCache[filename] = texture;
    return texture;
}

void Renderer::SpriteShadow(GLuint texture, Vec2 ground, float width, float length, int col, int row, int columns,
                            int rows, float opacity)
{
    if (!texture)
        return;
    SelectBatch(texture, 2);
    float u0 = float(col) / columns + .00025f, u1 = float(col + 1) / columns - .00025f;
    float v0 = float(row) / rows + .00025f, v1 = float(row + 1) / rows - .00025f;
    auto edges = atlasRowEdges.find(texture);
    if (edges != atlasRowEdges.end() && row + 1 < static_cast<int>(edges->second.size()))
    {
        v0 = edges->second[row] + .00025f;
        v1 = edges->second[row + 1] - .00025f;
    }
    // Three offset alpha silhouettes soften the penumbra without introducing a 3D shadow-map dependency.
    for (int pass = -1; pass <= 1; ++pass)
    {
        Vec2 offset(pass * 1.7f, pass * .7f), a = ground + Vec2(-width * .5f + length, length * .36f) + offset;
        Vec2 b = ground + Vec2(width * .5f + length, length * .36f) + offset,
             c = ground + Vec2(width * .5f, 0) + offset, d = ground + Vec2(-width * .5f, 0) + offset;
        const Vec2 points[] = {a, b, c, a, c, d}, uv[] = {{u0, v0}, {u1, v0}, {u1, v1}, {u0, v0}, {u1, v1}, {u0, v1}};
        for (int i = 0; i < 6; ++i)
            vertices.push_back({points[i].x, points[i].y, .003f, .007f, .006f, opacity / 3, uv[i].x, uv[i].y});
    }
}

void Renderer::BeginGpuProfile()
{
    if (!Profiler::Get().Enabled() || !Profiler::Get().InFrame())
        return;
    PROFILE_SCOPE("profiler.gpu_poll");
    for (auto& frame : gpuFrames)
    {
        if (!frame.pending)
            continue;
        GLint available = GL_FALSE;
        glGetQueryObjectiv(frame.queries[3], GL_QUERY_RESULT_AVAILABLE, &available);
        if (!available)
            continue;
        GLuint64 timestamps[4] = {};
        for (int i = 0; i < 4; ++i)
            glGetQueryObjectui64v(frame.queries[i], GL_QUERY_RESULT, &timestamps[i]);
        Profiler::Get().Gpu(frame.frame, (timestamps[1] - timestamps[0]) / 1000000.0,
                            (timestamps[2] - timestamps[1]) / 1000000.0, (timestamps[3] - timestamps[2]) / 1000000.0);
        frame.pending = false;
    }
    for (int i = 0; i < 8; ++i)
    {
        auto& frame = gpuFrames[i];
        if (frame.pending)
            continue;
        if (!frame.queries[0])
            glGenQueries(4, frame.queries);
        frame.frame = Profiler::Get().FrameId();
        activeGpuFrame = i;
        GpuMarker(0);
        return;
    }
    PROFILE_COUNT("profiler.gpu_ring_full_count", 1);
}

void Renderer::GpuMarker(int marker)
{
    if (activeGpuFrame >= 0)
        glQueryCounter(gpuFrames[activeGpuFrame].queries[marker], GL_TIMESTAMP);
}
