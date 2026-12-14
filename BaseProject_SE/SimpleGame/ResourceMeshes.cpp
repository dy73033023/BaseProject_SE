#include "stdafx.h"
#include "ResourceMeshes.h"
#include "Profiler.h"
#include <windows.h>
#include <wincodec.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace
{
    const char* MeshVertex = R"GLSL(#version 330 core
layout(location=0) in vec3 position;
layout(location=1) in vec3 normal;
layout(location=2) in vec2 uv;
layout(location=3) in vec4 color;
layout(location=4) in vec3 surface;
layout(location=5) in vec3 emission;
layout(location=6) in float joint;
uniform samplerBuffer bones;
uniform vec4 origin; // canvas xy, screen shake xy
uniform vec4 placement; // world units/metre, yaw, base height, animation time
uniform vec2 stretch;
uniform ivec4 frames; // matrices: active A/B, idle A/B
uniform vec3 blend; // active fraction, idle fraction, locomotion weight
uniform vec4 tint;
uniform int shadowPass;
uniform float wind;
uniform float viewScale;
out vec3 worldNormal;
out vec3 worldPosition;
out vec2 texcoord;
out vec4 baseColor;
out vec3 material;
out vec3 glow;
vec3 skin(vec3 value, float w, int first) {
    int offset = (first + int(joint)) * 3;
    vec4 v = vec4(value,w);
    return vec3(dot(texelFetch(bones,offset),v),dot(texelFetch(bones,offset+1),v),dot(texelFetch(bones,offset+2),v));
}
vec3 pose(vec3 value,float w) {
    if(joint < 0.0) return value;
    vec3 active = mix(skin(value,w,frames.x),skin(value,w,frames.y),blend.x);
    vec3 idle = mix(skin(value,w,frames.z),skin(value,w,frames.w),blend.y);
    return mix(idle,active,blend.z);
}
void main() {
    vec3 p = pose(position,1.0);
    vec3 n = pose(normal,0.0);
    p.x += sin(placement.w*1.7+p.x*1.8+p.z)*wind*max(0.0,p.y)*0.025;
    p.xz *= stretch;
    n.xz /= stretch;
    float c=cos(placement.y),s=sin(placement.y);
    p.xz=mat2(c,-s,s,c)*p.xz;
    n.xz=mat2(c,-s,s,c)*n.xz;
    p *= placement.x;
    p.y += placement.z;
    worldPosition=p;
    worldNormal=normalize(n);
    vec3 projected=p;
    if(shadowPass==1) {
        projected.xz += p.y*vec2(0.65,0.25);
        projected.y=8.0;
    }
    vec2 screen=origin.xy+origin.zw+vec2((projected.x-projected.z)*0.8,(projected.x+projected.z)*0.4-projected.y);
    // Same fixed quarter camera as SceneGraph. Higher world y or closer x/z wins.
    float depth=-(origin.y-435.0+(projected.x+projected.z)*0.4+projected.y*0.8)/20000.0;
    screen=vec2(640.0,435.0)+(screen-vec2(640.0,435.0))*viewScale;
    gl_Position=vec4(screen.x/640.0-1.0,1.0-screen.y/400.0,depth,1.0);
    texcoord=uv*max(stretch,vec2(1.0));
    baseColor=color*tint;
    material=surface;
    glow=emission;
})GLSL";

    const char* MeshFragment = R"GLSL(#version 330 core
in vec3 worldNormal;
in vec3 worldPosition;
in vec2 texcoord;
in vec4 baseColor;
in vec3 material;
in vec3 glow;
uniform sampler2DArray albedo;
uniform sampler2DArray normals;
uniform sampler2DArray roughness;
uniform int shadowPass;
uniform vec4 placement;
out vec4 fragment;
void main() {
    if(shadowPass==1) { fragment=vec4(0.005,0.009,0.012,0.19*baseColor.a); return; }
    vec3 n=normalize(worldNormal);
    if(!gl_FrontFacing) n=-n;
    vec3 color=baseColor.rgb;
    float rough=material.y;
    if(material.x>=0.0) {
        vec3 uvw=vec3(texcoord,material.x);
        color*=texture(albedo,uvw).rgb;
        rough*=texture(roughness,uvw).r;
        vec3 dp1=dFdx(worldPosition),dp2=dFdy(worldPosition);
        vec2 dt1=dFdx(texcoord),dt2=dFdy(texcoord);
        vec3 tangent=dp1*dt2.y-dp2*dt1.y;
        vec3 bitangent=-dp1*dt2.x+dp2*dt1.x;
        float handedness=sign(dt1.x*dt2.y-dt1.y*dt2.x);
        tangent*=handedness;
        bitangent*=handedness;
        float inv=inversesqrt(max(max(dot(tangent,tangent),dot(bitangent,bitangent)),0.00001));
        vec3 detail=texture(normals,uvw).xyz*2.0-1.0;
        detail.xy*=0.12;
        n=normalize(tangent*inv*detail.x+bitangent*inv*detail.y+n*detail.z);
    }
    vec3 light=normalize(vec3(-0.5,1.0,-0.4));
    vec3 view=normalize(vec3(1.0,1.2,1.0));
    float diffuse=max(dot(n,light),0.0);
    if(material.x==4.0) {
        float wet=smoothstep(0.15,0.65,sin(texcoord.x*2.1)*sin(texcoord.y*1.7));
        float ripple=sin(texcoord.x*26.0+placement.w*1.6)*sin(texcoord.y*23.0-placement.w*1.2);
        rough=mix(rough,0.12,wet);
        color=mix(color,color*vec3(0.65,0.8,0.85)+ripple*0.012,wet);
    }
    float rim=pow(1.0-max(dot(n,view),0.0),3.0)*0.10;
    float spec=pow(max(dot(n,normalize(light+view)),0.0),mix(80.0,8.0,rough));
    vec3 ambient=mix(vec3(0.18,0.23,0.25),vec3(0.40,0.47,0.46),n.y*0.5+0.5);
    vec3 lit=color*(ambient+diffuse*vec3(1.12,1.02,0.82))+rim*vec3(0.3,0.5,0.58);
    lit+=spec*mix(vec3(0.04),color,material.z)*(1.0-rough*0.7)+glow*2.0;
    fragment=vec4(lit,baseColor.a);
})GLSL";

    template <typename T> void Read(std::ifstream& input, T& value)
    {
        if (!input.read(reinterpret_cast<char*>(&value), sizeof(T)))
            throw std::runtime_error("Truncated Resource mesh cache");
    }

    std::vector<unsigned char> Pixels(IWICImagingFactory* factory, const std::wstring& path)
    {
        IWICBitmapDecoder* decoder = nullptr;
        IWICBitmapFrameDecode* frame = nullptr;
        IWICFormatConverter* converter = nullptr;
        HRESULT hr = factory->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ,
                                                        WICDecodeMetadataCacheOnLoad, &decoder);
        if (SUCCEEDED(hr))
            hr = decoder->GetFrame(0, &frame);
        if (SUCCEEDED(hr))
            hr = factory->CreateFormatConverter(&converter);
        if (SUCCEEDED(hr))
            hr = converter->Initialize(frame, GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr, 0,
                                       WICBitmapPaletteTypeCustom);
        UINT width = 0, height = 0;
        if (SUCCEEDED(hr))
            hr = converter->GetSize(&width, &height);
        std::vector<unsigned char> pixels(512 * 512 * 4);
        if (SUCCEEDED(hr) && width == 512 && height == 512)
            hr = converter->CopyPixels(nullptr, 512 * 4, static_cast<UINT>(pixels.size()), pixels.data());
        else
            hr = E_FAIL;
        if (converter)
            converter->Release();
        if (frame)
            frame->Release();
        if (decoder)
            decoder->Release();
        if (FAILED(hr))
            throw std::runtime_error("Missing or invalid 512px Resource texture");
        return pixels;
    }

    GLuint Compile(GLenum type, const char* source)
    {
        GLuint shader = glCreateShader(type);
        glShaderSource(shader, 1, &source, nullptr);
        glCompileShader(shader);
        GLint ok = 0;
        glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
        if (!ok)
        {
            char message[2048] = {};
            glGetShaderInfoLog(shader, sizeof(message), nullptr, message);
            std::cerr << "Resource shader: " << message << std::endl;
            glDeleteShader(shader);
            return 0;
        }
        return shader;
    }
} // namespace

ResourceMeshes::ResourceMeshes(const std::wstring& directory)
{
    PROFILE_SCOPE("resource.load_gpu_cache");
    try
    {
        std::ifstream input(directory + L"Runtime\\meshes.bin", std::ios::binary);
        char magic[8] = {};
        input.read(magic, 8);
        std::uint32_t version = 0, modelCount = 0, vertexCount = 0, texelCount = 0;
        Read(input, version);
        Read(input, modelCount);
        Read(input, vertexCount);
        Read(input, texelCount);
        if (std::string(magic, 8) != "KADAKU3D" || version != 1 || modelCount > 256 || vertexCount > 2000000 ||
            texelCount > 16000000)
            throw std::runtime_error("Invalid Resource mesh cache header");
        for (unsigned int i = 0; i < modelCount; ++i)
        {
            char name[64] = {};
            input.read(name, 64);
            Mesh mesh;
            unsigned int clips = 0;
            Read(input, mesh.first);
            Read(input, mesh.count);
            Read(input, mesh.bones);
            Read(input, clips);
            float bounds[6];
            Read(input, bounds);
            for (float bound : bounds)
            {
                if (!std::isfinite(bound))
                    throw std::runtime_error("Invalid Resource mesh bounds");
            }
            if (bounds[0] > bounds[3] || bounds[1] > bounds[4] || bounds[2] > bounds[5])
                throw std::runtime_error("Inverted Resource mesh bounds");
            mesh.bounds = {{bounds[0], bounds[2]}, {bounds[3], bounds[5]}, bounds[4]};
            if (mesh.first > vertexCount || mesh.count > vertexCount - mesh.first || mesh.bones > 64 || clips > 64 ||
                name[63] != 0)
                throw std::runtime_error("Invalid Resource mesh entry");
            for (unsigned int j = 0; j < clips; ++j)
            {
                char clipName[48] = {};
                input.read(clipName, 48);
                Clip clip;
                Read(input, clip.first);
                Read(input, clip.frames);
                Read(input, clip.duration);
                if (clipName[47] || clip.frames < 2 || clip.frames > 10000 || !std::isfinite(clip.duration) ||
                    clip.duration <= 0 ||
                    (std::uint64_t(clip.first) + std::uint64_t(clip.frames) * mesh.bones) * 3 > texelCount)
                    throw std::runtime_error("Invalid Resource animation entry");
                mesh.clips.emplace(clipName, clip);
            }
            if (!meshes.emplace(name, std::move(mesh)).second)
                throw std::runtime_error("Duplicate Resource mesh name");
        }
        std::vector<float> vertices(size_t(vertexCount) * 19), palette(size_t(texelCount) * 4);
        if (!input.read(reinterpret_cast<char*>(vertices.data()), vertices.size() * sizeof(float)) ||
            !input.read(reinterpret_cast<char*>(palette.data()), palette.size() * sizeof(float)))
            throw std::runtime_error("Truncated Resource geometry");
        GLint maxTexels = 0;
        glGetIntegerv(GL_MAX_TEXTURE_BUFFER_SIZE, &maxTexels);
        if (texelCount > static_cast<unsigned int>(maxTexels))
            throw std::runtime_error("GPU texture buffer cannot hold Resource animation cache");
        GLuint v = Compile(GL_VERTEX_SHADER, MeshVertex), f = Compile(GL_FRAGMENT_SHADER, MeshFragment);
        if (!v || !f)
        {
            if (v)
                glDeleteShader(v);
            if (f)
                glDeleteShader(f);
            throw std::runtime_error("Resource shader compilation failed");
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
            char message[2048] = {};
            glGetProgramInfoLog(program, sizeof(message), nullptr, message);
            std::cerr << message << std::endl;
            throw std::runtime_error("Resource shader link failed");
        }
        glUseProgram(program);
        originLocation = glGetUniformLocation(program, "origin");
        placementLocation = glGetUniformLocation(program, "placement");
        stretchLocation = glGetUniformLocation(program, "stretch");
        tintLocation = glGetUniformLocation(program, "tint");
        framesLocation = glGetUniformLocation(program, "frames");
        blendLocation = glGetUniformLocation(program, "blend");
        shadowLocation = glGetUniformLocation(program, "shadowPass");
        windLocation = glGetUniformLocation(program, "wind");
        viewScaleLocation = glGetUniformLocation(program, "viewScale");
        glUniform1i(glGetUniformLocation(program, "albedo"), 0);
        glUniform1i(glGetUniformLocation(program, "normals"), 1);
        glUniform1i(glGetUniformLocation(program, "roughness"), 2);
        glUniform1i(glGetUniformLocation(program, "bones"), 3);
        glGenVertexArrays(1, &vao);
        glBindVertexArray(vao);
        glGenBuffers(1, &vbo);
        glBindBuffer(GL_ARRAY_BUFFER, vbo);
        glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(float), vertices.data(), GL_STATIC_DRAW);
        const int widths[] = {3, 3, 2, 4, 3, 3, 1};
        size_t offset = 0;
        for (int attribute = 0; attribute < 7; ++attribute)
        {
            glEnableVertexAttribArray(attribute);
            glVertexAttribPointer(attribute, widths[attribute], GL_FLOAT, GL_FALSE, 19 * sizeof(float),
                                  reinterpret_cast<void*>(offset * sizeof(float)));
            offset += widths[attribute];
        }
        glGenBuffers(1, &boneBuffer);
        glBindBuffer(GL_TEXTURE_BUFFER, boneBuffer);
        glBufferData(GL_TEXTURE_BUFFER, palette.size() * sizeof(float), palette.data(), GL_STATIC_DRAW);
        glGenTextures(1, &boneTexture);
        glActiveTexture(GL_TEXTURE3);
        glBindTexture(GL_TEXTURE_BUFFER, boneTexture);
        glTexBuffer(GL_TEXTURE_BUFFER, GL_RGBA32F, boneBuffer);

        const HRESULT initialized = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        IWICImagingFactory* factory = nullptr;
        const HRESULT created =
            CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory));
        if (FAILED(created))
        {
            if (SUCCEEDED(initialized))
                CoUninitialize();
            throw std::runtime_error("Resource texture decoder initialization failed");
        }
        try
        {
            const wchar_t* layers[] = {L"AshSoil", L"Bark", L"Concrete", L"Moss", L"Mud", L"Rust", L"Stone", L"Timber"};
            const wchar_t* maps[] = {L"_BaseColor.png", L"_Normal.png", L"_Roughness.png"};
            glGenTextures(3, textures);
            for (int map = 0; map < 3; ++map)
            {
                glActiveTexture(GL_TEXTURE0 + map);
                glBindTexture(GL_TEXTURE_2D_ARRAY, textures[map]);
                glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, map == 0 ? GL_SRGB8_ALPHA8 : GL_RGBA8, 512, 512, 8, 0, GL_RGBA,
                             GL_UNSIGNED_BYTE, nullptr);
                for (int layer = 0; layer < 8; ++layer)
                {
                    const auto pixels = Pixels(factory, directory + L"Textures\\" + layers[layer] + maps[map]);
                    glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, layer, 512, 512, 1, GL_RGBA, GL_UNSIGNED_BYTE,
                                    pixels.data());
                }
                glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
                glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
                glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_REPEAT);
                glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_REPEAT);
                if (GLEW_EXT_texture_filter_anisotropic)
                {
                    GLfloat maximum = 1;
                    glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &maximum);
                    glTexParameterf(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAX_ANISOTROPY_EXT, std::min(8.f, maximum));
                }
            }
        }
        catch (...)
        {
            factory->Release();
            if (SUCCEEDED(initialized))
                CoUninitialize();
            throw;
        }
        factory->Release();
        if (SUCCEEDED(initialized))
            CoUninitialize();
        glActiveTexture(GL_TEXTURE0);
        PROFILE_COUNT("resource.cache_vertex_count", vertexCount);
        PROFILE_COUNT("resource.cache_gpu_bytes", (vertices.size() + palette.size()) * sizeof(float));
        PROFILE_COUNT("resource.cache_model_count", meshes.size());
        ready = true;
    }
    catch (const std::exception& error)
    {
        PROFILE_COUNT("resource.load_failure_count", 1);
        std::cerr << "Resource mesh load failed: " << error.what() << std::endl;
    }
}

ResourceMeshes::~ResourceMeshes()
{
    glDeleteTextures(3, textures);
    glDeleteTextures(1, &boneTexture);
    glDeleteBuffers(1, &boneBuffer);
    glDeleteBuffers(1, &vbo);
    glDeleteVertexArrays(1, &vao);
    if (program)
        glDeleteProgram(program);
}

ResourceBounds ResourceMeshes::Bounds(const std::string& name) const
{
    return meshes.at(name).bounds;
}

bool ResourceMeshes::Ready() const
{
    return ready;
}

void ResourceMeshes::Draw(const std::string& name, Vec2 origin, const ResourcePose& pose, Vec2 screenOffset,
                          float viewScale, const std::function<void(GLsizei, GLint)>& submit)
{
    PROFILE_SCOPE("resource.draw_mesh");
    const auto found = meshes.find(name);
    if (!ready || found == meshes.end())
    {
        PROFILE_COUNT("resource.missing_mesh_count", 1);
        return;
    }
    const Mesh& mesh = found->second;
    std::array<GLint, 4> frames = {};
    float fractions[2] = {};
    if (mesh.bones)
    {
        const char* idleName = name.compare(0, 5, "Quad_") == 0 ? "Q_Idle" : "H_Idle";
        for (int slot = 0; slot < 2; ++slot)
        {
            auto clip = mesh.clips.find(slot == 0 && pose.clip ? pose.clip : idleName);
            if (clip == mesh.clips.end())
                clip = mesh.clips.find(idleName);
            if (clip == mesh.clips.end())
                return;
            const Clip& c = clip->second;
            const float seconds = std::max(0.f, pose.seconds);
            const float phase = slot == 0 && !pose.loop ? std::min(seconds / c.duration, 1.f)
                                                        : std::fmod(seconds, c.duration) / c.duration;
            const float sample = phase * (c.frames - 1);
            const unsigned int a = static_cast<unsigned int>(sample), b = std::min(a + 1, c.frames - 1);
            frames[slot * 2] = c.first + a * mesh.bones;
            frames[slot * 2 + 1] = c.first + b * mesh.bones;
            fractions[slot] = sample - a;
        }
    }
    if (!bindingsValid)
    {
        glUseProgram(program);
        glBindVertexArray(vao);
        for (int map = 0; map < 3; ++map)
        {
            glActiveTexture(GL_TEXTURE0 + map);
            glBindTexture(GL_TEXTURE_2D_ARRAY, textures[map]);
        }
        glActiveTexture(GL_TEXTURE3);
        glBindTexture(GL_TEXTURE_BUFFER, boneTexture);
        bindingsValid = true;
        PROFILE_COUNT("resource.binding_change_count", 1);
    }
    else
        PROFILE_COUNT("resource.binding_reuse_count", 1);
    glUniform4f(originLocation, origin.x, origin.y, screenOffset.x, screenOffset.y);
    glUniform4f(placementLocation, pose.units, pose.yaw, pose.height, pose.seconds);
    glUniform2f(stretchLocation, pose.stretch.x, pose.stretch.y);
    glUniform4f(tintLocation, pose.tint.r, pose.tint.g, pose.tint.b, pose.tint.a);
    glUniform4iv(framesLocation, 1, frames.data());
    glUniform3f(blendLocation, fractions[0], fractions[1], pose.movement);
    glUniform1f(windLocation, pose.wind);
    glUniform1f(viewScaleLocation, viewScale);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    if (pose.shadow)
    {
        // Flattened faces overlap. Shade each receiver sample only once per caster.
        if (++shadowStamp > 255)
        {
            glClear(GL_STENCIL_BUFFER_BIT);
            shadowStamp = 1;
        }
        glEnable(GL_STENCIL_TEST);
        glStencilMask(0xff);
        glStencilFunc(GL_NOTEQUAL, shadowStamp, 0xff);
        glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
        glUniform1i(shadowLocation, 1);
        glDepthMask(GL_FALSE);
        submit(mesh.count, mesh.first);
        glDepthMask(GL_TRUE);
        glDisable(GL_STENCIL_TEST);
    }
    glUniform1i(shadowLocation, 0);
    // Translucent foreground objects must not occlude the player in the depth buffer.
    glDepthMask(pose.tint.a >= .99f ? GL_TRUE : GL_FALSE);
    submit(mesh.count, mesh.first);
    glDepthMask(GL_TRUE);
    glDisable(GL_DEPTH_TEST);
    glActiveTexture(GL_TEXTURE0);
    PROFILE_COUNT("resource.visible_mesh_count", 1);
}
