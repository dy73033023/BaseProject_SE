#pragma once
#include "LevelDefinition.h"
#include <cmath>

namespace VillageLayout
{
    const int Count = 5;
    const int Width = 155;
    const float Spacing = 4800.f;
    const float SafeHalfSize = 1400.f;

    inline Vec2 Center(int village = 0)
    {
        const Vec2 centers[] = {{2400, 7200}, {7200, 7200}, {12000, 7200}, {7200, 2400}, {7200, 12000}};
        return centers[village];
    }

    inline const char* Id(int village)
    {
        const char* ids[] = {"starting_village", "crossroads", "rust_harbor", "starlight", "ashworks"};
        return ids[village];
    }

    inline const wchar_t* Name(int village)
    {
        const wchar_t* names[] = {L"회색 보루", L"푸른 교차로", L"녹슨 항구", L"별빛 성소", L"잿불 공업지"};
        return names[village];
    }

    inline const wchar_t* Theme(int village)
    {
        const wchar_t* themes[] = {L"군사 요새", L"교역과 휴식", L"물류 기지", L"피난과 치유", L"정비와 생산"};
        return themes[village];
    }

    inline Color Tone(int village)
    {
        const Color tones[] = {{.85f, .95f, 1}, {.75f, 1, .8f}, {1, .86f, .7f}, {.85f, .83f, 1}, {1, .75f, .63f}};
        return tones[village];
    }

    inline int Find(Vec2 p)
    {
        for (int i = 0; i < Count; ++i)
        {
            const Vec2 d = p - Center(i);
            if (d.x >= -SafeHalfSize && d.x < SafeHalfSize && d.y >= -SafeHalfSize && d.y < SafeHalfSize)
                return i;
        }
        return -1;
    }

    inline bool BetweenVillages(Vec2 p)
    {
        if (Find(p) >= 0)
            return false;
        for (int end : {0, 2, 3, 4})
        {
            const Vec2 a = Center(1), d = Center(end) - a, q = p - a;
            const float t = std::max(0.f, std::min(1.f, (q.x * d.x + q.y * d.y) / (d.x * d.x + d.y * d.y)));
            const Vec2 offset = p - (a + d * t);
            if (offset.x * offset.x + offset.y * offset.y < 960 * 960)
                return true;
        }
        return false;
    }

    inline Vec2 Command(int village = 0)
    {
        return Center(village) + Vec2(-576, -576);
    }

    inline Vec2 Scout(int village = 0)
    {
        return Command(village) + Vec2(-384, 384);
    }

    inline Vec2 Medical(int village = 0)
    {
        return Center(village) + Vec2(-768, 192);
    }

    inline Vec2 Supplies(int village = 0)
    {
        return Center(village) + Vec2(384, -768);
    }

    inline Vec2 Workshop(int village = 0)
    {
        return Center(village) + Vec2(864, -672);
    }

    inline Vec2 Residences(int village = 0)
    {
        return Center(village) + Vec2(-384, 768);
    }

    inline Vec2 Landing(int village = 0)
    {
        return Center(village) + Vec2(1152, 192);
    }
} // namespace VillageLayout

LevelDefinition MakeVillageDefinition();
