// Standalone regression checks; intentionally not part of the game executable.
// Build with Actor.cpp and SceneGraph.cpp, /std:c++14 /EHsc /Y-.
#include "../ActorCollection.h"
#include <cassert>
#include <stdexcept>

struct TestActor : Actor
{
    explicit TestActor(Vec2 p = Vec2()) : Actor(p)
    {
    }
};

int main()
{
    SceneGraph scene;
    Actor& parent = scene.Create("Parent", ActorLayer::World, {10, 20});
    Actor& child = scene.Create("Child", ActorLayer::World, {3, 4}, parent.Id());
    assert(child.WorldPosition().x == 13 && child.WorldPosition().y == 24);
    parent.position = {20, 30};
    assert(child.WorldPosition().x == 23 && child.WorldPosition().y == 34);
    parent.visible = false;
    assert(!child.IsVisible() && child.IsActive());
    parent.enabled = false;
    assert(!child.IsActive());
    parent.enabled = parent.visible = true;
    assert(!scene.Reparent(parent.Id(), child.Id()));
    assert(!scene.Reparent(child.Id(), child.Id()));
    assert(!scene.Reparent(child.Id(), 999999));
    assert(scene.Reparent(child.Id(), 0));
    assert(child.WorldPosition().x == 23 && child.WorldPosition().y == 34);
    assert(scene.Reparent(child.Id(), parent.Id(), false));
    assert(child.WorldPosition().x == 43 && child.WorldPosition().y == 64);

    scene.SetCollider(child.Id(), {5, 5});
    assert(scene.Blocked({43, 64}, 1));
    parent.position = {40, 50};
    assert(!scene.Blocked({43, 64}, 1));
    assert(scene.Blocked({63, 84}, 1));
    child.collisionEnabled = []
    {
        return false;
    };
    assert(!scene.Blocked({63, 84}, 1));
    child.collisionEnabled = {};

    ActorCollection<TestActor> actors(scene, parent.Id(), "Typed", ActorLayer::World);
    const ActorId first = actors.push_back(TestActor({1, 1})).Id();
    const Actor* address = scene.Find(first);
    for (int i = 0; i < 200; ++i)
    {
        actors.push_back(TestActor({float(i), 0}));
    }
    assert(scene.Find(first) == address);
    scene.Find(first)->enabled = false;
    assert(actors.size() == 200);
    scene.Find(first)->enabled = true;
    actors.erase(actors.begin());
    assert(!scene.Find(first) && actors.size() == 200);
    actors.RemoveIf(
        [](const TestActor& actor)
        {
            return actor.position.x < 100;
        });
    assert(actors.size() == 100);

    std::vector<int> drawn;
    Actor& front = scene.Create("Front", ActorLayer::World, {50, 50});
    front.draw = [&](const Actor&)
    {
        drawn.push_back(2);
    };
    Actor& rear = scene.Create("Rear", ActorLayer::World, {5, 5});
    rear.draw = [&](const Actor&)
    {
        drawn.push_back(1);
    };
    scene.Create("HUD", ActorLayer::UserInterface, {-100, -100}).draw = [&](const Actor&)
    {
        drawn.push_back(3);
    };
    scene.Draw(ActorLayer::Background, ActorLayer::Overlay);
    assert((drawn == std::vector<int>{1, 2, 3}));

    const ActorId parentId = parent.Id(), childId = child.Id();
    scene.Destroy(parentId);
    scene.CollectGarbage();
    assert(!scene.Find(parentId) && !scene.Find(childId) && actors.size() == 0);

    int victimTicks = 0;
    Actor& killer = scene.Create("Killer", ActorLayer::World);
    Actor& victim = scene.Create("Victim", ActorLayer::World);
    const ActorId victimId = victim.Id();
    victim.update = [&](float)
    {
        ++victimTicks;
    };
    killer.update = [&](float)
    {
        scene.Destroy(victimId);
        scene.CollectGarbage();
    };
    scene.Update(.016f);
    assert(!scene.Find(victimId) && victimTicks == 0);

    Actor& throwingParent = scene.Create("ThrowingParent", ActorLayer::World, {25, 0});
    Actor& throwing = scene.Create("Throwing", ActorLayer::World, {}, throwingParent.Id());
    throwing.draw = [](const Actor&)
    {
        throw std::runtime_error("Expected test failure");
    };
    try
    {
        scene.Draw(ActorLayer::World, ActorLayer::World);
        assert(false);
    }
    catch (const std::runtime_error&)
    {
    }
    assert(scene.DrawingParentOffset().x == 0);
    return 0;
}
