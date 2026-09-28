#include "stdafx.h"
#include "Actor.h"
#include "SceneGraph.h"

Actor::Actor(Vec2 location) : position(location)
{
}

// Copying gameplay spawn data creates a detached actor; identity and callbacks
// are never copied. The scene assigns a fresh ID on insertion.
Actor::Actor(const Actor& other)
    : position(other.position), name(other.name), layer(other.layer), enabled(other.enabled), visible(other.visible),
      collisionHalfSize(other.collisionHalfSize), collisionRadius(other.collisionRadius),
      staticCollider(other.staticCollider), renderHalfSize(other.renderHalfSize), collidable(other.collidable)
{
}

ActorId Actor::Id() const
{
    return id;
}

void Actor::Tick(float dt)
{
    if (update)
    {
        update(dt);
    }
}

void Actor::Render() const
{
    if (draw)
    {
        draw(*this);
    }
}

ActorId Actor::Parent() const
{
    return parent;
}

Vec2 Actor::WorldPosition() const
{
    const Actor* ancestor = graph ? graph->Find(parent) : nullptr;
    return ancestor ? ancestor->WorldPosition() + position : position;
}

void Actor::SetWorldPosition(Vec2 location)
{
    if (graph)
        graph->InvalidateCollisionIndex();
    const Actor* ancestor = graph ? graph->Find(parent) : nullptr;
    position = ancestor ? location - ancestor->WorldPosition() : location;
}

bool Actor::IsActive() const
{
    const Actor* ancestor = graph ? graph->Find(parent) : nullptr;
    return !destroyed && enabled && (!ancestor || ancestor->IsActive());
}

bool Actor::IsVisible() const
{
    const Actor* ancestor = graph ? graph->Find(parent) : nullptr;
    return !destroyed && visible && (!ancestor || ancestor->IsVisible());
}
