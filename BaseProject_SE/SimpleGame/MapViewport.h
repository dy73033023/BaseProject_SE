#pragma once
#include "Renderer.h"
#include <algorithm>

// Shared world-to-map projection. All clipping happens before the 2D batch is submitted.
struct MapViewport
{
    Vec2 minimum, maximum, origin, extent;

    static MapViewport Around(Vec2 center, float worldSize, float span, Vec2 origin, Vec2 extent)
    {
        span = std::max(1.f, std::min(worldSize, span));
        const Vec2 low(std::max(0.f, std::min(worldSize - span, center.x - span * .5f)),
                       std::max(0.f, std::min(worldSize - span, center.y - span * .5f)));
        return {low, low + Vec2(span, span), origin, extent};
    }

    Vec2 Project(Vec2 world) const
    {
        return {origin.x + (world.x - minimum.x) * extent.x / (maximum.x - minimum.x),
                origin.y + (world.y - minimum.y) * extent.y / (maximum.y - minimum.y)};
    }

    bool Contains(Vec2 world, float padding = 0) const
    {
        const Vec2 point = Project(world);
        return point.x >= origin.x + padding && point.y >= origin.y + padding &&
               point.x <= origin.x + extent.x - padding && point.y <= origin.y + extent.y - padding;
    }

    bool Clip(Vec2 low, Vec2 high, Vec2& topLeft, Vec2& size) const
    {
        low = {std::max(minimum.x, low.x), std::max(minimum.y, low.y)};
        high = {std::min(maximum.x, high.x), std::min(maximum.y, high.y)};
        if (low.x >= high.x || low.y >= high.y)
            return false;
        topLeft = Project(low);
        size = Project(high) - topLeft;
        return true;
    }
};
