#pragma once
#include "Actor.h"
#include <map>
#include <memory>
#include <vector>

class SceneGraph
{
  public:
    SceneGraph() = default;
    SceneGraph(const SceneGraph&) = delete;
    SceneGraph& operator=(const SceneGraph&) = delete;
    SceneGraph(SceneGraph&&) = delete;
    SceneGraph& operator=(SceneGraph&&) = delete;

    Actor& Add(std::unique_ptr<Actor> actor, ActorId parent = 0);
    Actor& Create(const std::string& name, ActorLayer layer, Vec2 position = Vec2(), ActorId parent = 0);
    Actor* Find(ActorId id) const;
    bool Reparent(ActorId child, ActorId parent, bool preserveWorldPosition = true);
    void Destroy(ActorId id);
    void DestroyChildren(ActorId parent);
    void CollectGarbage();
    void Update(float dt);
    void Draw(ActorLayer first, ActorLayer last);
    Vec2 DrawingParentOffset() const;
    std::vector<ActorId> Children(ActorId parent) const;
    bool Blocked(Vec2 position, float radius) const;
    bool ClearLine(Vec2 from, Vec2 to) const;
    const std::vector<ActorId>& Colliders() const;
    void SetCollider(ActorId id, Vec2 halfSize);

  private:
    std::map<ActorId, std::unique_ptr<Actor>> actors;
    ActorId nextId = 1;
    Vec2 drawingParentOffset;
    int traversalDepth = 0;
    std::vector<ActorId> colliders;
};
