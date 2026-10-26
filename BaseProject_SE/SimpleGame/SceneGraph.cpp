#include "stdafx.h"
#include "Profiler.h"
#include "SceneGraph.h"
#include <algorithm>
#include <stdexcept>
#include <cmath>

namespace
{
    constexpr float CollisionCellSize = 192;

    std::uint64_t CellKey(int x, int y)
    {
        return (std::uint64_t(static_cast<std::uint32_t>(x)) << 32) | static_cast<std::uint32_t>(y);
    }

    struct TraversalScope
    {
        int& depth;
        Vec2& offset;
        Vec2 previous;

        TraversalScope(int& depth, Vec2& offset) : depth(depth), offset(offset), previous(offset)
        {
            ++depth;
        }

        ~TraversalScope()
        {
            offset = previous;
            --depth;
        }
    };
} // namespace

Actor& SceneGraph::Add(std::unique_ptr<Actor> actor, ActorId parent)
{
    if (!actor || actor->graph || (parent && !Find(parent)))
    {
        throw std::invalid_argument("Invalid actor or parent");
    }
    actor->id = nextId++;
    actor->parent = parent;
    actor->graph = this;
    Actor& result = *actor;
    actors.emplace(result.Id(), std::move(actor));
    childIndex[parent].push_back(result.Id());
    if (result.collidable)
    {
        colliders.push_back(result.Id());
        InvalidateCollisionIndex();
    }
    return result;
}

Actor& SceneGraph::Create(const std::string& name, ActorLayer layer, Vec2 position, ActorId parent)
{
    std::unique_ptr<Actor> actor(new Actor(position));
    actor->callbackOnly = true;
    actor->name = name;
    actor->layer = layer;
    return Add(std::move(actor), parent);
}

Actor* SceneGraph::Find(ActorId id) const
{
    const auto found = actors.find(id);
    return found != actors.end() && !found->second->destroyed ? found->second.get() : nullptr;
}

std::vector<ActorId> SceneGraph::Children(ActorId parent) const
{
    std::vector<ActorId> result;
    const auto children = childIndex.find(parent);
    if (children == childIndex.end())
        return result;
    for (ActorId id : children->second)
    {
        if (Find(id))
        {
            result.push_back(id);
        }
    }
    std::sort(result.begin(), result.end());
    return result;
}

bool SceneGraph::Reparent(ActorId child, ActorId parent, bool preserveWorldPosition)
{
    Actor* actor = Find(child);
    if (!actor || child == parent || (parent && !Find(parent)))
    {
        return false;
    }
    for (Actor* ancestor = Find(parent); ancestor; ancestor = Find(ancestor->Parent()))
    {
        if (ancestor == actor)
        {
            return false;
        }
    }
    const Vec2 world = actor->WorldPosition();
    auto& previous = childIndex[actor->parent];
    previous.erase(std::remove(previous.begin(), previous.end(), child), previous.end());
    childIndex[parent].push_back(child);
    actor->parent = parent;
    InvalidateCollisionIndex();
    if (preserveWorldPosition)
    {
        actor->SetWorldPosition(world);
    }
    return true;
}

void SceneGraph::Destroy(ActorId id)
{
    Actor* actor = Find(id);
    if (!actor)
    {
        return;
    }
    for (ActorId child : Children(id))
    {
        Destroy(child);
    }
    actor->destroyed = true;
    garbage.push_back(id);
}

void SceneGraph::DestroyChildren(ActorId parent)
{
    for (ActorId child : Children(parent))
    {
        Destroy(child);
    }
}

void SceneGraph::CollectGarbage()
{
    PROFILE_SCOPE("scene.garbage_collect");
    if (traversalDepth || garbage.empty())
    {
        return;
    }
    for (ActorId id : garbage)
    {
        const auto entry = actors.find(id);
        if (entry != actors.end())
        {
            auto& siblings = childIndex[entry->second->parent];
            siblings.erase(std::remove(siblings.begin(), siblings.end(), entry->first), siblings.end());
            childIndex.erase(entry->first);
            actors.erase(entry);
        }
    }
    garbage.clear();
    colliders.erase(std::remove_if(colliders.begin(), colliders.end(),
                                   [this](ActorId id)
                                   {
                                       return !Find(id);
                                   }),
                    colliders.end());
}

const std::vector<ActorId>& SceneGraph::Colliders() const
{
    return colliders;
}

bool SceneGraph::Blocked(Vec2 position, float radius) const
{
    PROFILE_SCOPE("collision.overlap");
    for (ActorId id : CollisionCandidates(position - Vec2(radius, radius), position + Vec2(radius, radius)))
    {
        const Actor* actor = Find(id);
        if (!actor || !actor->collidable || !actor->IsActive() ||
            (actor->collisionEnabled && !actor->collisionEnabled()))
        {
            continue;
        }
        const Vec2 center = actor->WorldPosition();
        if (actor->collisionRadius > 0)
        {
            const Vec2 delta = position - center;
            if (delta.x * delta.x + delta.y * delta.y <
                (radius + actor->collisionRadius) * (radius + actor->collisionRadius))
                return true;
            continue;
        }
        const Vec2 half = actor->collisionHalfSize;
        const Vec2 nearest(std::max(center.x - half.x, std::min(position.x, center.x + half.x)),
                           std::max(center.y - half.y, std::min(position.y, center.y + half.y)));
        const Vec2 delta = position - nearest;
        if (delta.x * delta.x + delta.y * delta.y <= radius * radius)
        {
            return true;
        }
    }
    return false;
}

bool SceneGraph::ClearLine(Vec2 from, Vec2 to) const
{
    PROFILE_SCOPE("collision.line_of_sight");
    const Vec2 delta = to - from;
    const int steps = std::max(1, int(std::sqrt(delta.x * delta.x + delta.y * delta.y) / 8) + 1);
    for (ActorId id : CollisionCandidates({std::min(from.x, to.x) - 2, std::min(from.y, to.y) - 2},
                                          {std::max(from.x, to.x) + 2, std::max(from.y, to.y) + 2}))
    {
        const Actor* actor = Find(id);
        if (!actor || !actor->collidable || !actor->IsActive() ||
            (actor->collisionEnabled && !actor->collisionEnabled()))
            continue;
        const Vec2 center = actor->WorldPosition();
        const Vec2 half = actor->collisionRadius > 0 ? Vec2(actor->collisionRadius, actor->collisionRadius)
                                                     : actor->collisionHalfSize;
        if (std::max(from.x, to.x) + 2 < center.x - half.x || std::min(from.x, to.x) - 2 > center.x + half.x ||
            std::max(from.y, to.y) + 2 < center.y - half.y || std::min(from.y, to.y) - 2 > center.y + half.y)
            continue;
        // Retain the same radius and sample locations; resolve actor state only once per collider.
        for (int step = 0; step <= steps; ++step)
        {
            const Vec2 p = from + delta * (float(step) / steps);
            if (actor->collisionRadius > 0)
            {
                const Vec2 d = p - center;
                if (d.x * d.x + d.y * d.y < (actor->collisionRadius + 2) * (actor->collisionRadius + 2))
                    return false;
                continue;
            }
            const Vec2 nearest(std::max(center.x - half.x, std::min(p.x, center.x + half.x)),
                               std::max(center.y - half.y, std::min(p.y, center.y + half.y)));
            const Vec2 d = p - nearest;
            if (d.x * d.x + d.y * d.y <= 4)
                return false;
        }
    }
    return true;
}

void SceneGraph::Update(float dt)
{
    PROFILE_SCOPE("scene.update");
    PROFILE_COUNT("scene.actor_count", actors.size());
    PROFILE_COUNT("scene.collider_count", colliders.size());
    CollectGarbage();
    InvalidateCollisionIndex();
    std::vector<ActorId> order;
    for (const auto& entry : actors)
    {
        // Create() produces callback-only base actors; derived virtual Tick implementations still run.
        if (!entry.second->callbackOnly || entry.second->update)
            order.push_back(entry.first);
    }
    std::sort(order.begin(), order.end());
    {
        TraversalScope traversal(traversalDepth, drawingParentOffset);
        for (ActorId id : order)
        {
            Actor* actor = Find(id);
            if (actor && actor->IsActive())
            {
                actor->Tick(dt);
            }
        }
    }
    CollectGarbage();
}

void SceneGraph::Draw(ActorLayer first, ActorLayer last)
{
    PROFILE_SCOPE("scene.draw");

    struct Entry
    {
        ActorId id;
        ActorLayer layer;
        float depth;
    };

    std::vector<Entry> order;
    std::function<void(ActorId, Vec2)> collect = [&](ActorId parent, Vec2 parentPosition)
    {
        const auto children = childIndex.find(parent);
        if (children == childIndex.end())
            return;
        for (ActorId id : children->second)
        {
            const Actor* actor = Find(id);
            if (!actor || !actor->enabled || !actor->visible)
                continue;
            PROFILE_COUNT("scene.draw_visited_count", 1);
            const Vec2 p = parentPosition + actor->position;
            bool inside = true;
            if (projectToScreen && actor->renderHalfSize.x > 0 && actor->renderHalfSize.y > 0)
            {
                const Vec2 screen = projectToScreen(p);
                const Vec2 half = actor->renderHalfSize;
                inside = screen.x + half.x >= 0 && screen.x - half.x <= 1280 && screen.y + half.y >= 0 &&
                         screen.y - half.y <= 800;
            }
            if (!inside)
            {
                PROFILE_COUNT("scene.culled_count", 1);
            }
            if (inside && actor->layer >= first && actor->layer <= last)
                order.push_back({id, actor->layer, actor->layer == ActorLayer::World ? p.x + p.y : 0});
            collect(id, p);
        }
    };
    {
        PROFILE_SCOPE("scene.collect_visible");
        collect(0, {});
    }
    {
        PROFILE_SCOPE("scene.sort_visible");
        // ActorId is a unique final tie-breaker: stable_sort adds scratch allocation
        // without changing the resulting painter order.
        std::sort(order.begin(), order.end(),
                  [](const Entry& a, const Entry& b)
                  {
                      if (a.layer != b.layer)
                          return a.layer < b.layer;
                      return a.depth != b.depth ? a.depth < b.depth : a.id < b.id;
                  });
    }
    {
        PROFILE_SCOPE("scene.render_callbacks");
        TraversalScope traversal(traversalDepth, drawingParentOffset);
        for (const Entry& entry : order)
        {
            Actor* actor = Find(entry.id);
            if (actor && actor->IsActive() && actor->IsVisible())
            {
                const Actor* parent = Find(actor->Parent());
                drawingParentOffset = parent ? parent->WorldPosition() : Vec2();
                PROFILE_COUNT("scene.rendered_count", 1);
                actor->Render();
            }
        }
    }
}

Vec2 SceneGraph::DrawingParentOffset() const
{
    return drawingParentOffset;
}

void SceneGraph::SetCollider(ActorId id, Vec2 halfSize, bool isStatic)
{
    Actor* actor = Find(id);
    if (!actor)
    {
        return;
    }
    actor->collidable = true;
    actor->collisionRadius = 0;
    actor->staticCollider = isStatic;
    actor->collisionHalfSize = {std::max(0.f, halfSize.x), std::max(0.f, halfSize.y)};
    if (std::find(colliders.begin(), colliders.end(), id) == colliders.end())
    {
        colliders.push_back(id);
    }
    InvalidateCollisionIndex();
}

void SceneGraph::SetCircleCollider(ActorId id, float radius, bool isStatic)
{
    SetCollider(id, {}, isStatic);
    if (Actor* actor = Find(id))
        actor->collisionRadius = std::max(0.f, radius);
}

void SceneGraph::InvalidateCollisionIndex()
{
    collisionIndexDirty = true;
}

std::vector<ActorId> SceneGraph::CollisionCandidates(Vec2 minimum, Vec2 maximum) const
{
    PROFILE_SCOPE("collision.broadphase");
    if (collisionIndexDirty && CollisionGeometryUnchanged())
    {
        collisionIndexDirty = false;
        PROFILE_COUNT("collision.index_reuse_count", 1);
    }
    if (collisionIndexDirty)
    {
        PROFILE_SCOPE("collision.rebuild_index");
        indexedGeometry.clear();
        collisionCells.clear();
        dynamicColliders.clear();
        for (ActorId id : colliders)
        {
            const Actor* actor = Find(id);
            if (!actor)
                continue;
            const Vec2 indexedHalf = actor->collisionRadius > 0 ? Vec2(actor->collisionRadius, actor->collisionRadius)
                                                                : actor->collisionHalfSize;
            indexedGeometry.push_back({id, actor->staticCollider, actor->WorldPosition(), indexedHalf});
            if (!actor->staticCollider)
            {
                dynamicColliders.push_back(id);
                continue;
            }
            const Vec2 p = actor->WorldPosition();
            const Vec2 half = actor->collisionRadius > 0 ? Vec2(actor->collisionRadius, actor->collisionRadius)
                                                         : actor->collisionHalfSize;
            const int x0 = int(std::floor((p.x - half.x) / CollisionCellSize));
            const int x1 = int(std::floor((p.x + half.x) / CollisionCellSize));
            const int y0 = int(std::floor((p.y - half.y) / CollisionCellSize));
            const int y1 = int(std::floor((p.y + half.y) / CollisionCellSize));
            if ((double(x1) - x0 + 1) * (double(y1) - y0 + 1) > 4096)
            {
                dynamicColliders.push_back(id);
                continue;
            }
            for (int y = y0; y <= y1; ++y)
                for (int x = x0; x <= x1; ++x)
                    collisionCells[CellKey(x, y)].push_back(id);
        }
        collisionIndexDirty = false;
    }
    const int x0 = int(std::floor(minimum.x / CollisionCellSize));
    const int x1 = int(std::floor(maximum.x / CollisionCellSize));
    const int y0 = int(std::floor(minimum.y / CollisionCellSize));
    const int y1 = int(std::floor(maximum.y / CollisionCellSize));
    if ((double(x1) - x0 + 1) * (double(y1) - y0 + 1) > 4096)
        return colliders;
    std::vector<ActorId> candidates = dynamicColliders;
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x)
        {
            const auto cell = collisionCells.find(CellKey(x, y));
            if (cell != collisionCells.end())
                candidates.insert(candidates.end(), cell->second.begin(), cell->second.end());
        }
    std::sort(candidates.begin(), candidates.end());
    candidates.erase(std::unique(candidates.begin(), candidates.end()), candidates.end());
    PROFILE_COUNT("collision.candidate_count", candidates.size());
    return candidates;
}

bool SceneGraph::CollisionGeometryUnchanged() const
{
    PROFILE_SCOPE("collision.validate_index");
    if (indexedGeometry.size() != colliders.size())
        return false;
    for (size_t i = 0; i < colliders.size(); ++i)
    {
        const auto& previous = indexedGeometry[i];
        const Actor* actor = Find(colliders[i]);
        if (!actor || previous.id != colliders[i] || previous.isStatic != actor->staticCollider)
            return false;
        if (!actor->staticCollider)
            continue;
        const Vec2 center = actor->WorldPosition();
        const Vec2 half = actor->collisionRadius > 0 ? Vec2(actor->collisionRadius, actor->collisionRadius)
                                                     : actor->collisionHalfSize;
        if (center.x != previous.center.x || center.y != previous.center.y || half.x != previous.half.x ||
            half.y != previous.half.y)
            return false;
    }
    return true;
}
