#pragma once
#include "Renderer.h"
#include <cstdint>
#include <functional>

class SceneGraph;
using ActorId = std::uint64_t;

enum class ActorLayer
{
    Background,
    Ground,
    GroundDetail,
    Shadows,
    World,
    Effects,
    Atmosphere,
    UserInterface,
    Overlay
};

// One actor is a logical placed object. Its triangles, text glyphs and sprite
// vertices remain renderer primitives, rather than thousands of scene nodes.
class Actor
{
  public:
    explicit Actor(Vec2 location = Vec2());
    Actor(const Actor& other);
    virtual ~Actor() = default;
    Actor& operator=(const Actor&) = delete;

    ActorId Id() const;
    ActorId Parent() const;
    Vec2 WorldPosition() const;
    void SetWorldPosition(Vec2 location);
    bool IsActive() const;
    bool IsVisible() const;
    virtual void Tick(float dt);
    virtual void Render() const;

    Vec2 position;
    std::string name;
    ActorLayer layer = ActorLayer::World;
    bool enabled = true;
    bool visible = true;
    Vec2 collisionHalfSize;
    float collisionRadius = 0;
    bool staticCollider = false;
    // Conservative screen-space extent around the projected origin. Zero disables culling.
    Vec2 renderHalfSize;
    bool collidable = false;
    std::function<bool()> collisionEnabled;
    std::function<void(float)> update;
    std::function<void(const Actor&)> draw;

  private:
    friend class SceneGraph;
    SceneGraph* graph = nullptr;
    ActorId id = 0, parent = 0;
    bool destroyed = false;
    bool callbackOnly = false;
};
