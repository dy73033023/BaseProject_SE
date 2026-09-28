#include "stdafx.h"
#include "Profiler.h"
#include "ModelCache.h"
#include <windows.h>
#include <shlobj.h>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <utility>
#include <algorithm>

namespace
{
    using Mesh = std::vector<Renderer::ModelVertex>;
    const int CacheVersion = 2;

    void Triangle(Mesh& mesh, Vec2 a, Vec2 b, Vec2 c, Color color, float motion = 0, float phase = 0)
    {
        mesh.push_back({a, color, motion, phase});
        mesh.push_back({b, color, motion, phase});
        mesh.push_back({c, color, motion, phase});
    }

    void Rectangle(Mesh& mesh, float x, float y, float width, float height, Color color, float motion = 0,
                   float phase = 0)
    {
        Triangle(mesh, {x, y}, {x + width, y}, {x + width, y + height}, color, motion, phase);
        Triangle(mesh, {x, y}, {x + width, y + height}, {x, y + height}, color, motion, phase);
    }

    void Oval(Mesh& mesh, Vec2 center, float rx, float ry, Color color, float motion = 0, float phase = 0)
    {
        for (int segment = 0; segment < 24; ++segment)
        {
            const float a = segment * 6.2831853f / 24;
            const float b = (segment + 1) * 6.2831853f / 24;
            const float lightA = .61f + .29f * std::max(0.f, -std::cos(a) * .6f - std::sin(a) * .8f);
            const float lightB = .61f + .29f * std::max(0.f, -std::cos(b) * .6f - std::sin(b) * .8f);
            mesh.push_back({center + Vec2(-rx * .15f, -ry * .18f), color.Shade(1.18f), motion, phase});
            mesh.push_back({center + Vec2(std::cos(a) * rx, std::sin(a) * ry), color.Shade(lightA), motion, phase});
            mesh.push_back({center + Vec2(std::cos(b) * rx, std::sin(b) * ry), color.Shade(lightB), motion, phase});
        }
    }

    void Panel(Mesh& mesh, float x, float y, float width, float height, Color color, float motion = 0, float phase = 0)
    {
        Rectangle(mesh, x, y, width, height, color.Shade(.42f), motion, phase);
        Rectangle(mesh, x + 1, y + 1, width - 2, height - 2, color.Shade(1.2f), motion, phase);
        Rectangle(mesh, x + 2, y + 3, width - 4, height - 4, color, motion, phase);
    }

    std::wstring CachePath()
    {
        wchar_t folder[MAX_PATH] = {};
        if (FAILED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, folder)))
        {
            return {};
        }

        const std::wstring directory = std::wstring(folder) + L"\\GameSoftwareEngineering";
        if (!CreateDirectoryW(directory.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS)
        {
            return {};
        }

        return directory + L"\\level-one-models-v2.cache";
    }
} // namespace

ModelCache::ModelCache()
{
    const std::wstring path = CachePath();
    if (!path.empty() && Load(path))
    {
        status = L"모델 캐시 불러옴";
        return;
    }

    Generate();
    status = !path.empty() && Save(path) ? L"모델 캐시 생성·저장 완료" : L"모델 사용 중 · 캐시 저장 실패";
}

const std::vector<Renderer::ModelVertex>& ModelCache::Get(Kind kind) const
{
    return meshes[kind];
}

const std::wstring& ModelCache::Status() const
{
    return status;
}

void ModelCache::Generate()
{
    PROFILE_SCOPE("model.generate");
    for (Mesh& mesh : meshes)
    {
        mesh.clear();
    }

    Mesh& marine = meshes[Marine];
    const Color dark(.08f, .10f, .12f), steel(.35f, .41f, .44f), blue(.12f, .25f, .44f);
    Rectangle(marine, -23, -71, 46, 32, dark);
    Rectangle(marine, -27, -69, 9, 25, steel);
    Rectangle(marine, 18, -69, 9, 25, steel);
    Oval(marine, {-13, -13}, 12, 16, dark, 3, 0);
    Oval(marine, {13, -13}, 12, 16, dark, 3, 3.14159f);
    Rectangle(marine, -22, -30, 17, 21, blue, 3, 0);
    Rectangle(marine, 5, -30, 17, 21, blue, 3, 3.14159f);
    Oval(marine, {0, -45}, 24, 25, dark);
    Oval(marine, {0, -49}, 21, 22, blue);
    Oval(marine, {-25, -54}, 14, 15, steel, 1, 0);
    Oval(marine, {25, -54}, 14, 15, blue, 1, 3.14159f);
    Rectangle(marine, -16, -55, 32, 5, Color(.73f, .62f, .32f));
    Oval(marine, {0, -75}, 12, 15, steel);
    Rectangle(marine, -9, -79, 18, 4, Color(1.8f, .12f, .05f));
    Rectangle(marine, 8, -43, 39, 11, dark, 1, 0);
    Rectangle(marine, 39, -42, 13, 8, steel, 1, 0);
    Rectangle(marine, -18, -33, 36, 7, dark);

    // Layered plates, rivets and joints retain the simple primitive construction.
    const Color gold(.72f, .57f, .28f);
    for (int side : {-1, 1})
    {
        const float phase = side < 0 ? 0.f : 3.14159f;
        const float legX = side < 0 ? -23.f : 6.f;
        Panel(marine, legX, -26, 17, 18, blue, 3, phase);
        Oval(marine, {side * 14.f, -28}, 9, 7, steel, 3, phase);
        Panel(marine, legX - 2, -8, 21, 7, dark, 3, phase);
        Oval(marine, {side * 25.f, -54}, 14, 14, gold, 1, phase);
        Oval(marine, {side * 25.f, -55}, 11, 11, side < 0 ? steel : blue, 1, phase);
        for (int rivet = 0; rivet < 3; ++rivet)
        {
            Oval(marine, {side * (20.f + rivet * 4.f), -48}, 1.2f, 1.2f, steel, 1, phase);
        }
        Panel(marine, side < 0 ? -18.f : 6.f, -48, 12, 13, blue);
    }
    Rectangle(marine, -3, -56, 6, 14, gold);
    Triangle(marine, {-3, -53}, {-16, -57}, {-10, -50}, gold);
    Triangle(marine, {3, -53}, {16, -57}, {10, -50}, gold);
    Oval(marine, {0, -51}, 3, 4, steel);
    Panel(marine, -8, -73, 16, 8, steel);
    for (int slot = 0; slot < 4; ++slot)
    {
        Rectangle(marine, -6 + slot * 3.f, -71, 1, 4, dark);
    }
    Panel(marine, 13, -44, 31, 12, dark, 1);
    Rectangle(marine, 16, -42, 22, 2, steel, 1);
    for (int vent = 0; vent < 5; ++vent)
    {
        Rectangle(marine, 18 + vent * 4.f, -38, 2, 3, steel.Shade(.6f), 1);
    }
    Oval(marine, {-13, -36}, 3, 3, Color(.6f, .11f, .07f));
    Rectangle(marine, -15, -33, 4, 12, Color(.67f, .61f, .40f));

    Mesh& creature = meshes[Creature];
    const Color flesh(.47f, .35f, .25f), shell(.25f, .13f, .24f), bone(.78f, .70f, .48f);
    for (int side : {-1, 1})
    {
        const float phase = side < 0 ? 0 : 3.14159f;
        Triangle(creature, {side * 10.f, -20}, {side * 32.f, -6}, {side * 15.f, -2}, flesh, 3, phase);
        Triangle(creature, {side * 13.f, -30}, {side * 43.f, -38}, {side * 27.f, -13}, bone, 2, phase);
    }
    Oval(creature, {0, -27}, 19, 22, flesh);
    Oval(creature, {0, -39}, 17, 13, shell);
    Triangle(creature, {-17, -40}, {0, -60}, {17, -40}, shell);
    Oval(creature, {0, -27}, 11, 9, bone);
    Rectangle(creature, -8, -31, 16, 3, Color(1.6f, .33f, .03f));
    for (int plate = 0; plate < 4; ++plate)
    {
        const float y = -53 + plate * 6.f;
        Triangle(creature, {-15, y + 9}, {0, y - 4}, {15, y + 9}, shell.Shade(1.3f - plate * .1f));
        Triangle(creature, {-12, y + 7}, {0, y + 2}, {12, y + 7}, flesh.Shade(.6f));
    }
    for (int side : {-1, 1})
    {
        for (int rib = 0; rib < 4; ++rib)
        {
            Triangle(creature, {side * 7.f, -29 + rib * 4.f}, {side * 17.f, -32 + rib * 4.f},
                     {side * 16.f, -28 + rib * 4.f}, bone.Shade(.72f));
        }
        Triangle(creature, {side * 29.f, -30}, {side * 47.f, -51}, {side * 37.f, -19}, bone, 2,
                 side < 0 ? 0.f : 3.14159f);
        Oval(creature, {side * 6.f, -33}, 2, 1.5f, Color(2.2f, .42f, .03f));
    }

    Mesh& supply = meshes[Supply];
    Rectangle(supply, -16, -24, 32, 23, dark);
    Rectangle(supply, -14, -22, 28, 18, steel);
    Rectangle(supply, -4, -21, 8, 16, Color(.85f, .85f, .75f));
    Rectangle(supply, -10, -16, 20, 6, Color(.85f, .85f, .75f));
    for (int side : {-1, 1})
    {
        Panel(supply, side < 0 ? -17.f : 11.f, -25, 6, 25, steel);
        Oval(supply, {side * 14.f, -20}, 1, 1, Color(.8f, .77f, .6f));
        Oval(supply, {side * 14.f, -6}, 1, 1, Color(.8f, .77f, .6f));
    }

    Mesh& ruin = meshes[Ruin];
    const Color stone(.25f, .29f, .26f), edge(.16f, .20f, .19f);
    Triangle(ruin, {-76.8f, 0}, {0, 38.4f}, {0, -16.6f}, edge);
    Triangle(ruin, {-76.8f, 0}, {0, -16.6f}, {-76.8f, -55}, edge);
    Triangle(ruin, {0, 38.4f}, {76.8f, 0}, {76.8f, -55}, stone);
    Triangle(ruin, {0, 38.4f}, {76.8f, -55}, {0, -16.6f}, stone);
    Triangle(ruin, {0, -93.4f}, {76.8f, -55}, {0, -16.6f}, stone.Shade(1.4f));
    Triangle(ruin, {0, -93.4f}, {0, -16.6f}, {-76.8f, -55}, stone.Shade(1.4f));
    Rectangle(ruin, -3, -52, 6, 27, Color(.56f, .45f, .24f));
    for (int seam = 0; seam < 3; ++seam)
    {
        const float offset = seam * 16.f;
        Triangle(ruin, {-75, -48 + offset}, {0, -10 + offset}, {0, -8 + offset}, edge.Shade(.6f));
        Triangle(ruin, {0, -10 + offset}, {75, -48 + offset}, {0, -8 + offset}, edge.Shade(.7f));
    }
    for (int stoneIndex = 0; stoneIndex < 12; ++stoneIndex)
    {
        const float x = -48 + (stoneIndex % 4) * 29.f;
        const float y = -57 + (stoneIndex / 4) * 9.f;
        Triangle(ruin, {x, y}, {x + 11, y - 6}, {x + 19, y + 2}, stone.Shade(.65f));
    }
    Panel(ruin, -8, -48, 16, 25, edge);
    Rectangle(ruin, -1, -45, 2, 17, gold.Shade(.6f));

    Mesh& fern = meshes[Fern];
    for (int stem = 0; stem < 7; ++stem)
    {
        const float spread = (stem - 3) * 12.f;
        const float height = 28.f + (3 - std::abs(stem - 3)) * 8;
        Triangle(fern, {-2, 0}, {spread, -height}, {2, 0}, Color(.13f, .22f, .10f), 1.1f, stem);
        for (int leaf = 1; leaf <= 5; ++leaf)
        {
            const float t = leaf / 6.f;
            const Vec2 center(spread * t, -height * t);
            const float width = 15 * (1 - t) + 3;
            Triangle(fern, center, center + Vec2(-width, -7), center + Vec2(1, -8), Color(.17f, .27f, .10f), 1.2f,
                     stem);
            Triangle(fern, center, center + Vec2(width, -6), center + Vec2(0, -8), Color(.12f, .20f, .08f), 1.2f, stem);
        }
    }

    Mesh& rubble = meshes[Rubble];
    for (int piece = 0; piece < 9; ++piece)
    {
        const float x = -23 + (piece * 17 % 47);
        const float y = -3 - (piece * 13 % 15);
        Triangle(rubble, {x - 8, y}, {x + 2, y - 9}, {x + 9, y + 2}, stone.Shade(.85f));
        Triangle(rubble, {x - 8, y}, {x + 9, y + 2}, {x + 3, y + 6}, edge);
    }

    Mesh& beacon = meshes[Beacon];
    Oval(beacon, {0, 0}, 25, 10, dark);
    Panel(beacon, -12, -52, 24, 48, steel);
    Panel(beacon, -18, -70, 36, 24, dark);
    Rectangle(beacon, -13, -65, 26, 13, Color(.12f, 1.4f, 1.2f));
    Rectangle(beacon, -2, -102, 4, 32, steel);
    Oval(beacon, {0, -104}, 4, 4, Color(2, .5f, .1f));
}

bool ModelCache::Load(const std::wstring& path)
{
    PROFILE_SCOPE("model.cache_load");
    std::ifstream input(path.c_str());
    std::string magic;
    int version = 0;
    if (!(input >> magic >> version) || magic != "GSE_MODELS" || version != CacheVersion)
    {
        return false;
    }

    std::array<Mesh, Count> loaded;
    for (Mesh& mesh : loaded)
    {
        int count = 0;
        if (!(input >> count) || count <= 0 || count > 12000 || count % 3 != 0)
        {
            return false;
        }

        for (int i = 0; i < count; ++i)
        {
            Renderer::ModelVertex vertex;
            if (!(input >> vertex.position.x >> vertex.position.y >> vertex.color.r >> vertex.color.g >>
                  vertex.color.b >> vertex.color.a >> vertex.motion >> vertex.phase))
            {
                return false;
            }

            for (float value : {vertex.position.x, vertex.position.y, vertex.color.r, vertex.color.g, vertex.color.b,
                                vertex.color.a, vertex.motion, vertex.phase})
            {
                if (!std::isfinite(value) || std::abs(value) > 1000)
                {
                    return false;
                }
            }

            if (vertex.color.a < 0 || vertex.color.a > 1 || std::abs(vertex.motion) > 10)
            {
                return false;
            }
            mesh.push_back(vertex);
        }
    }

    input >> std::ws;
    if (!input.eof())
    {
        return false;
    }

    meshes = std::move(loaded);
    return true;
}

bool ModelCache::Save(const std::wstring& path) const
{
    PROFILE_SCOPE("model.cache_save");
    const std::wstring temporary = path + L".tmp";
    std::ofstream output(temporary.c_str(), std::ios::trunc);
    output << "GSE_MODELS " << CacheVersion << '\n' << std::setprecision(9);
    for (const Mesh& mesh : meshes)
    {
        output << mesh.size() << '\n';
        for (const Renderer::ModelVertex& vertex : mesh)
        {
            output << vertex.position.x << ' ' << vertex.position.y << ' ' << vertex.color.r << ' ' << vertex.color.g
                   << ' ' << vertex.color.b << ' ' << vertex.color.a << ' ' << vertex.motion << ' ' << vertex.phase
                   << '\n';
        }
    }

    output.close();
    if (!output)
    {
        DeleteFileW(temporary.c_str());
        return false;
    }

    if (!MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
    {
        DeleteFileW(temporary.c_str());
        return false;
    }
    return true;
}
