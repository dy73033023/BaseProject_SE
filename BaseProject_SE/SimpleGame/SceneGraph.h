#pragma once
#include "Actor.h"
#include <unordered_map>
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
    void SetCollider(ActorId id, Vec2 halfSize, bool isStatic = false);
    void SetCircleCollider(ActorId id, float radius, bool isStatic = false);
    void InvalidateCollisionIndex();
    std::function<Vec2(Vec2)> projectToScreen;

  private:
    std::unordered_map<ActorId, std::unique_ptr<Actor>> actors;
    std::unordered_map<ActorId, std::vector<ActorId>> childIndex;
    std::vector<ActorId> garbage;
    ActorId nextId = 1;
    Vec2 drawingParentOffset;
    int traversalDepth = 0;
    std::vector<ActorId> colliders;

    struct ColliderGeometry
    {
        ActorId id;
        bool isStatic;
        Vec2 center, half;
    };

    mutable std::vector<ColliderGeometry> indexedGeometry;
    bool CollisionGeometryUnchanged() const;
    mutable bool collisionIndexDirty = true;
    mutable std::unordered_map<std::uint64_t, std::vector<ActorId>> collisionCells;
    mutable std::vector<ActorId> dynamicColliders;
    std::vector<ActorId> CollisionCandidates(Vec2 minimum, Vec2 maximum) const;
};
