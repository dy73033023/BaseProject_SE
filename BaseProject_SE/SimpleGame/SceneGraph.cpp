#include "stdafx.h"
#include "SceneGraph.h"
#include <algorithm>
#include <stdexcept>
#include <cmath>

namespace
{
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
    if (result.collidable)
    {
        colliders.push_back(result.Id());
    }
    return result;
}

Actor& SceneGraph::Create(const std::string& name, ActorLayer layer, Vec2 position, ActorId parent)
{
    std::unique_ptr<Actor> actor(new Actor(position));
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
    for (const auto& entry : actors)
    {
        if (entry.second->parent == parent && !entry.second->destroyed)
        {
            result.push_back(entry.first);
        }
    }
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
    actor->parent = parent;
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
    if (traversalDepth)
    {
        return;
    }
    for (auto entry = actors.begin(); entry != actors.end();)
    {
        if (entry->second->destroyed)
        {
            entry = actors.erase(entry);
        }
        else
        {
            ++entry;
        }
    }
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
    for (ActorId id : colliders)
    {
        const Actor* actor = Find(id);
        if (!actor || !actor->collidable || !actor->IsActive() ||
            (actor->collisionEnabled && !actor->collisionEnabled()))
        {
            continue;
        }
        const Vec2 center = actor->WorldPosition();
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
    const Vec2 delta = to - from;
    const int steps = std::max(1, int(std::sqrt(delta.x * delta.x + delta.y * delta.y) / 8) + 1);
    for (int step = 0; step <= steps; ++step)
    {
        if (Blocked(from + delta * (float(step) / steps), 2))
        {
            return false;
        }
    }
    return true;
}

void SceneGraph::Update(float dt)
{
    CollectGarbage();
    std::vector<ActorId> order;
    for (const auto& entry : actors)
    {
        order.push_back(entry.first);
    }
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
    struct Entry
    {
        ActorId id;
        ActorLayer layer;
        float depth;
    };

    std::vector<Entry> order;
    for (const auto& entry : actors)
    {
        const Actor& actor = *entry.second;
        if (actor.IsActive() && actor.IsVisible() && actor.layer >= first && actor.layer <= last)
        {
            const Vec2 p = actor.WorldPosition();
            order.push_back({actor.Id(), actor.layer, actor.layer == ActorLayer::World ? p.x + p.y : 0});
        }
    }
    std::stable_sort(order.begin(), order.end(),
                     [](const Entry& a, const Entry& b)
                     {
                         return a.layer != b.layer ? a.layer < b.layer : a.depth < b.depth;
                     });
    {
        TraversalScope traversal(traversalDepth, drawingParentOffset);
        for (const Entry& entry : order)
        {
            Actor* actor = Find(entry.id);
            if (actor && actor->IsActive() && actor->IsVisible())
            {
                const Actor* parent = Find(actor->Parent());
                drawingParentOffset = parent ? parent->WorldPosition() : Vec2();
                actor->Render();
            }
        }
    }
}

Vec2 SceneGraph::DrawingParentOffset() const
{
    return drawingParentOffset;
}

void SceneGraph::SetCollider(ActorId id, Vec2 halfSize)
{
    Actor* actor = Find(id);
    if (!actor)
    {
        return;
    }
    actor->collidable = true;
    actor->collisionHalfSize = {std::max(0.f, halfSize.x), std::max(0.f, halfSize.y)};
    if (std::find(colliders.begin(), colliders.end(), id) == colliders.end())
    {
        colliders.push_back(id);
    }
}
