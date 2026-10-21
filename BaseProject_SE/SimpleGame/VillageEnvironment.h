#pragma once
#include "LevelDefinition.h"

namespace VillageLayout
{
    inline Vec2 Center()
    {
        return {2640, 2640};
    }

    inline Vec2 Command()
    {
        return Center() + Vec2(-576, -576);
    }

    inline Vec2 Medical()
    {
        return Center() + Vec2(-768, 192);
    }

    inline Vec2 Supplies()
    {
        return Center() + Vec2(0, -768);
    }

    inline Vec2 Workshop()
    {
        return Center() + Vec2(672, -576);
    }

    inline Vec2 Residences()
    {
        return Center() + Vec2(-96, 768);
    }

    inline Vec2 Landing()
    {
        return Center() + Vec2(1152, 192);
    }
} // namespace VillageLayout

LevelDefinition MakeVillageDefinition();
