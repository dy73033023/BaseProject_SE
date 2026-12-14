// Standalone regression checks; intentionally not part of the game executable.
// Build with Actor.cpp and SceneGraph.cpp, /std:c++14 /EHsc /Y-.
#include "../ActorCollection.h"
#include "../MapViewport.h"
#include <cassert>
#include <cmath>
#include <stdexcept>

struct TestActor : Actor
{
    explicit TestActor(Vec2 p = Vec2()) : Actor(p)
    {
    }
};

int main()
{
    const MapViewport local = MapViewport::Around({40, 40}, 1000, 200, {10, 20}, {100, 100});
    assert(local.minimum.x == 0 && local.minimum.y == 0);
    assert(local.Project({100, 100}).x == 60 && local.Project({100, 100}).y == 70);
    assert(!local.Contains({201, 100}) && !local.Contains({0, 0}, 2));
    const MapViewport edgeMap = MapViewport::Around({990, 990}, 1000, 200, {}, {100, 100});
    assert(edgeMap.maximum.x == 1000 && edgeMap.minimum.x == 800);
    Vec2 clipped, extent;
    assert(local.Clip({-20, -20}, {50, 50}, clipped, extent));
    assert(clipped.x == 10 && clipped.y == 20 && extent.x == 25 && extent.y == 25);
    assert(!local.Clip({201, 0}, {250, 50}, clipped, extent));
    const MapViewport full = MapViewport::Around({}, 100, 300, {}, {140, 140});
    assert(full.minimum.x == 0 && full.maximum.x == 100 && full.Project({100, 100}).x == 140);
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
    SceneGraph culled;
    culled.projectToScreen = [](Vec2 world)
    {
        return world;
    };
    int visibleCount = 0;
    Actor& offscreen = culled.Create("Offscreen", ActorLayer::Ground, {-200, 200});
    offscreen.renderHalfSize = {50, 50};
    offscreen.draw = [&](const Actor&)
    {
        ++visibleCount;
    };
    Actor& edge = culled.Create("Edge", ActorLayer::Ground, {-25, 200});
    edge.renderHalfSize = {50, 50};
    edge.draw = [&](const Actor&)
    {
        ++visibleCount;
    };
    Actor& visibleChild = culled.Create("VisibleChild", ActorLayer::Ground, {300, 0}, offscreen.Id());
    visibleChild.renderHalfSize = {50, 50};
    visibleChild.draw = [&](const Actor&)
    {
        ++visibleCount;
    };
    culled.Draw(ActorLayer::Ground, ActorLayer::Ground);
    assert(visibleCount == 2); // A culled parent must not hide an independently visible child.
    SceneGraph sight;
    for (int i = 0; i < 12; ++i)
    {
        Actor& wall = sight.Create("Wall", ActorLayer::World, {float(i * 90), float((i % 3) * 70)});
        sight.SetCollider(wall.Id(), {18, 22}, true);
    }
    for (int i = 0; i < 50; ++i)
    {
        const Vec2 from(float(i * 23), -80), to(float(1100 - i * 19), 250);
        const Vec2 delta = to - from;
        const int steps = std::max(1, int(std::sqrt(delta.x * delta.x + delta.y * delta.y) / 8) + 1);
        bool reference = true;
        for (int step = 0; step <= steps; ++step)
            reference = reference && !sight.Blocked(from + delta * (float(step) / steps), 2);
        assert(sight.ClearLine(from, to) == reference);
    }
    SceneGraph spatial;
    for (int i = 0; i < 1200; ++i)
    {
        const Vec2 p(float((i * 37) % 1200 - 50), float((i * 13) % 400 - 100));
        bool expected = false;
        for (int j = 0; j < 12; ++j)
        {
            const Vec2 c(float(j * 90), float((j % 3) * 70));
            const Vec2 nearest(std::max(c.x - 18, std::min(p.x, c.x + 18)),
                               std::max(c.y - 22, std::min(p.y, c.y + 22)));
            const Vec2 d = p - nearest;
            expected = expected || d.x * d.x + d.y * d.y <= 18 * 18;
        }
        assert(sight.Blocked(p, 18) == expected);
    }
    Actor& movingParent = spatial.Create("Parent", ActorLayer::World, {-210, -192});
    Actor& circle = spatial.Create("Circle", ActorLayer::World, {}, movingParent.Id());
    spatial.SetCircleCollider(circle.Id(), 20, true);
    assert(spatial.Blocked({-210, -192}, 5));
    assert(!spatial.Blocked({-181, -192}, 9));
    assert(spatial.Blocked({-182, -192}, 9));
    movingParent.SetWorldPosition({400, 100});
    assert(!spatial.Blocked({-210, -192}, 5));
    assert(spatial.Blocked({400, 100}, 5));
    movingParent.enabled = false;
    assert(!spatial.Blocked({400, 100}, 5));
    movingParent.enabled = true;
    circle.position = {100, 0};
    spatial.Update(.016f); // Direct edits before Update are reflected in the next query.
    assert(spatial.Blocked({500, 100}, 5));
    Actor& dynamic = spatial.Create("Dynamic", ActorLayer::World, {800, 0});
    spatial.SetCollider(dynamic.Id(), {10, 10});
    assert(spatial.Blocked({800, 0}, 1));
    dynamic.position = {1000, 0};
    assert(!spatial.Blocked({800, 0}, 1));
    assert(spatial.Blocked({1000, 0}, 1));
    spatial.Destroy(circle.Id());
    spatial.CollectGarbage();
    assert(!spatial.Blocked({500, 100}, 5));
    return 0;
}
