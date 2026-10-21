#include "stdafx.h"
#include "VillageEnvironment.h"
#include "Profiler.h"
#include <cmath>

namespace
{
    class VillageEnvironment final : public LevelEnvironment
    {
      public:
        explicit VillageEnvironment(LevelEnvironmentContext context) : c(context)
        {
        }

        void Build() override
        {
            PROFILE_SCOPE("village.build");
            c.scene.DestroyChildren(c.root.Id());
            c.scene.CollectGarbage();
            c.map.Configure(55, 96, VillageLayout::Center());
            // Chunked terrain keeps the larger town from becoming thousands of tile actors.
            for (int y = 0; y < 11; ++y)
            {
                for (int x = 0; x < 11; ++x)
                {
                    Actor& ground = c.scene.Create("Village.Ground", ActorLayer::Ground,
                                                   {x * 480.f + 240, y * 480.f + 240}, c.root.Id());
                    ground.renderHalfSize = {420, 230};
                    ground.draw = [this](const Actor& actor)
                    {
                        const Vec2 p = actor.position;
                        const bool paved = std::abs(p.x - 2640) < 280 || std::abs(p.y - 2640) < 280;
                        Quad(p - Vec2(240, 240), p + Vec2(240, 240), paved ? 2 : 8,
                             paved ? Color(.8f, .83f, .77f) : Color(.54f, .67f, .59f));
                    };
                }
            }
            Road(VillageLayout::Command(), VillageLayout::Center());
            Road(VillageLayout::Medical(), VillageLayout::Center());
            Road(VillageLayout::Supplies(), VillageLayout::Center());
            Road(VillageLayout::Workshop(), VillageLayout::Center());
            Road(VillageLayout::Residences(), VillageLayout::Center());
            Road(VillageLayout::Landing(), VillageLayout::Center());

            Facility(VillageLayout::Command(), 0, 0, L"지휘소 · 경비 / 정찰", 370);
            Facility(VillageLayout::Center() + Vec2(192, -192), 0, 0, L"광장 안내소", 210);
            Facility(VillageLayout::Medical(), 1, 0, L"의무소 · 치료", 330);
            Facility(VillageLayout::Supplies(), 2, 0, L"보급창고 · 물자 교환", 350);
            Facility(VillageLayout::Workshop(), 3, 0, L"정비소 · 통신 의뢰", 350);
            Facility(VillageLayout::Residences(), 0, 1, L"거주 구역", 360);
            Facility(VillageLayout::Residences() + Vec2(384, 192), 0, 1, L"", 310);

            for (int i = 0; i < 28; ++i)
            {
                const float a = i * 6.2831853f / 28;
                const Vec2 p = VillageLayout::Center() + Vec2(std::cos(a) * 1900, std::sin(a) * 1900);
                Facility(p, i % 3 == 0 ? 2 : 3, 1, L"", i % 3 == 0 ? 320.f : 150.f);
            }
            for (int i = 0; i < 12; ++i)
            {
                const Vec2 p = VillageLayout::Center() + Vec2((i % 4 - 1.5f) * 480, (i / 4 - 1) * 672);
                Facility(p + Vec2(192, 144), 3, 1, L"", 125);
            }
            for (int edge = 0; edge < 4; ++edge)
            {
                const Vec2 p = edge == 0   ? Vec2(48, 2640)
                               : edge == 1 ? Vec2(5232, 2640)
                               : edge == 2 ? Vec2(2640, 48)
                                           : Vec2(2640, 5232);
                Actor& boundary = c.scene.Create("Village.Boundary", ActorLayer::World, p, c.root.Id());
                c.scene.SetCollider(boundary.Id(), edge < 2 ? Vec2(48, 2640) : Vec2(2640, 48), true);
            }
        }

      private:
        LevelEnvironmentContext c;

        Vec2 Project(Vec2 p) const
        {
            p = p - c.camera;
            return {640 + (p.x - p.y) * .8f, 435 + (p.x + p.y) * .4f};
        }

        void Quad(Vec2 a, Vec2 b, int material, Color tint)
        {
            const Vec2 x(b.x, a.y), y(a.x, b.y);
            c.renderer.MaterialQuad(Project(a), Project(x), Project(b), Project(y), a, x, b, y, material, tint);
        }

        void Road(Vec2 from, Vec2 to)
        {
            const Vec2 delta = to - from;
            const float length = std::sqrt(delta.x * delta.x + delta.y * delta.y);
            const Vec2 side(-delta.y / length * 86, delta.x / length * 86);
            Actor& road = c.scene.Create("Village.Road", ActorLayer::GroundDetail, {}, c.root.Id());
            road.draw = [this, from, to, side](const Actor&)
            {
                c.renderer.MaterialQuad(Project(from - side), Project(to - side), Project(to + side),
                                        Project(from + side), from - side, to - side, to + side, from + side, 2,
                                        Color(.94f, .9f, .78f));
            };
        }

        void Facility(Vec2 position, int column, int row, std::wstring label, float size)
        {
            Actor& actor = c.scene.Create("Village.Facility", ActorLayer::World, position, c.root.Id());
            actor.renderHalfSize = {size, size + 80};
            if (!label.empty())
                c.scene.SetCollider(actor.Id(), {66, 66}, true);
            actor.draw = [this, column, row, label, size](const Actor& actor)
            {
                const Vec2 p = Project(actor.position);
                c.renderer.SoftEllipse(p + Vec2(8, 10), size * .42f, size * .18f, Color(0, 0, 0, .36f));
                if (c.settlementAtlas)
                    c.renderer.Sprite(c.settlementAtlas, p + Vec2(-size * .5f, -size * .85f), {size, size}, column, row,
                                      4, 2);
                else if (c.environmentAtlas)
                    c.renderer.Sprite(c.environmentAtlas, p + Vec2(-size * .5f, -size * .85f), {size, size}, 2, 1, 4,
                                      2);
                c.renderer.SoftEllipse(p + Vec2(0, -35), 30, 19, Color(1.6f, .96f, .36f, .12f));
                const Vec2 delta = c.player - actor.position;
                if (!label.empty() && delta.x * delta.x + delta.y * delta.y < 640 * 640)
                    c.renderer.Text(p.x - 105, p.y - size * .88f, label, Color(.94f, .79f, .5f), .7f);
            };
        }
    };
} // namespace

LevelDefinition MakeVillageDefinition()
{
    LevelDefinition definition;
    definition.safeVillage = true;
    definition.id = "kadaku_village";
    definition.title = L"회색 보루 · 시작 마을";
    definition.description = L"주민의 의뢰와 보급을 준비한 뒤 동쪽 출격장에서 E로 전장에 출발하십시오.";
    definition.transportPosition = VillageLayout::Landing();
    definition.monitorRegions.push_back({"starting_village", L"회색 보루", {0, 0}, {5280, 5280}});
    definition.createEnvironment = [](LevelEnvironmentContext context)
    {
        return std::unique_ptr<LevelEnvironment>(new VillageEnvironment(context));
    };
    return definition;
}
