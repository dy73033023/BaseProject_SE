#include "stdafx.h"
#include "VillageEnvironment.h"
#include "Profiler.h"
#include <cmath>
#include <algorithm>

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
            c.map.Configure(VillageLayout::Width, 96, VillageLayout::Center());
            // Chunked terrain keeps the larger town from becoming thousands of tile actors.
            for (int y = 0; y < 31; ++y)
            {
                for (int x = 0; x < 31; ++x)
                {
                    Actor& ground = c.scene.Create("Village.Ground", ActorLayer::Ground,
                                                   {x * 480.f + 240, y * 480.f + 240}, c.root.Id());
                    ground.renderHalfSize = {420, 230};
                    const Vec2 p = ground.position;
                    bool paved = false;
                    for (int town = 0; town < VillageLayout::Count; ++town)
                    {
                        const Vec2 d = p - VillageLayout::Center(town);
                        paved = paved || (std::abs(d.x) < 280 && std::abs(d.y) < 1200) ||
                                (std::abs(d.y) < 280 && std::abs(d.x) < 1200);
                    }
                    const int town = VillageLayout::Find(p);
                    const std::string model = paved       ? "Terrain_Stone"
                                              : town == 4 ? "Terrain_AshSoil"
                                                          : "Terrain_Meadow";
                    const Color tone = town >= 0 ? VillageLayout::Tone(town) : Color(.85f, .95f, .85f);
                    const Color tint(.65f + tone.r * .35f, .65f + tone.g * .35f, .65f + tone.b * .35f);
                    ground.draw = [this, model, tint](const Actor& actor)
                    {
                        ResourcePose pose;
                        pose.shadow = false;
                        pose.seconds = c.time;
                        pose.tint = tint;
                        c.renderer.Mesh(model, Project(actor.position), pose);
                    };
                }
            }
            for (int destination : {0, 2, 3, 4})
            {
                Road(VillageLayout::Center(1), VillageLayout::Center(destination));
                const Vec2 from = VillageLayout::Center(1), delta = VillageLayout::Center(destination) - from;
                const Vec2 direction = delta * (1.f / VillageLayout::Spacing), side(-direction.y, direction.x);
                for (int step = 14; step < 36; ++step)
                {
                    for (int sign : {-1, 1})
                    {
                        const Vec2 position =
                            from + direction * (step * 96.f) + side * (sign * (340.f + step % 3 * 120));
                        if (VillageLayout::Find(position) >= 0)
                            continue;
                        Actor& brush =
                            c.scene.Create("Region.RoadsideVegetation", ActorLayer::World, position, c.root.Id());
                        brush.renderHalfSize = {160, 180};
                        brush.draw = [this, step](const Actor& actor)
                        {
                            const Vec2 p = Project(actor.position);
                            ResourcePose pose;
                            pose.units = 42;
                            pose.yaw = step * .63f;
                            pose.seconds = c.time;
                            pose.wind = step % 3 == 0 ? 0.f : 1.f;
                            c.renderer.Mesh(step % 3 == 0 ? "Rock_Medium" : "Fern_Wide", p, pose);
                        };
                    }
                }
            }
            for (int town = 0; town < VillageLayout::Count; ++town)
            {
                tone = VillageLayout::Tone(town);
                Actor& plaza =
                    c.scene.Create("Village.Plaza", ActorLayer::GroundDetail, VillageLayout::Center(town), c.root.Id());
                plaza.renderHalfSize = {340, 180};
                const Color plazaTone = tone;
                plaza.draw = [this, plazaTone](const Actor& actor)
                {
                    ResourcePose pose;
                    pose.units = 32;
                    pose.height = 8;
                    pose.shadow = false;
                    pose.tint = plazaTone;
                    c.renderer.Mesh("Terrain_Stone", Project(actor.position), pose);
                };
                Road(VillageLayout::Command(town), VillageLayout::Center(town));
                Road(VillageLayout::Scout(town), VillageLayout::Center(town));
                Road(VillageLayout::Medical(town), VillageLayout::Center(town));
                Road(VillageLayout::Supplies(town), VillageLayout::Center(town));
                Road(VillageLayout::Workshop(town), VillageLayout::Center(town));
                Road(VillageLayout::Residences(town), VillageLayout::Center(town));
                Road(VillageLayout::Landing(town), VillageLayout::Center(town));

                Facility(VillageLayout::Command(town), "Facility_Command", L"지휘소 · 경비 / 정찰");
                Facility(VillageLayout::Scout(town), "Facility_Guide", L"정찰 대기소 · 탐사 의뢰");
                Facility(VillageLayout::Medical(town), "Facility_Medical", L"의무소 · 치료");
                Facility(VillageLayout::Supplies(town), "Facility_Supplies", L"보급창고 · 물자 교환");
                Facility(VillageLayout::Workshop(town), "Facility_Workshop", L"정비소 · 통신 의뢰");
                Facility(VillageLayout::Residences(town), "Facility_Residence", L"거주 구역");
                Facility(VillageLayout::Residences(town) + Vec2(768, 192), "Facility_Residence", L"");

                if (town > 0)
                    Facility(VillageLayout::Landing(town) + Vec2(0, -480), "Transport_Gate",
                             L"출격 지원시설 · 출격은 회색 보루");

                for (int i = 0; i < 28; ++i)
                {
                    const float a = i * 6.2831853f / 28;
                    const Vec2 p = VillageLayout::Center(town) + Vec2(std::cos(a) * 1320, std::sin(a) * 1320);
                    // Leave the cardinal approach roads and the transfer entrance open.
                    if (std::abs(std::sin(a)) > .16f && std::abs(std::cos(a)) > .16f)
                        Prop(p, "Fence_2m", 1.5707963f - a, 48);
                }
                for (int i = 0; i < 12; ++i)
                {
                    const Vec2 p = VillageLayout::Center(town) + Vec2((i % 4 - 1.5f) * 480, (i / 4 - 1) * 672);
                    const char* dressing[] = {"Lantern", "Barrel", "Crate_Wood", "Crate_Medical"};
                    Prop(p + Vec2(192, 144), dressing[(i + town) % 4], i * .7f, 42);
                }
            }
            for (int y = 1; y < 30; ++y)
            {
                for (int x = 1; x < 30; ++x)
                {
                    const Vec2 p(x * 480.f + 110 + (y % 3) * 63, y * 480.f + 150 + (x % 3) * 47);
                    if (VillageLayout::Find(p) >= 0 || VillageLayout::BetweenVillages(p))
                        continue;
                    const char* nature[] = {"Jungle_Tree_A", "Jungle_Tree_B", "Jungle_Tree_C",      "Rock_Large",
                                            "Fallen_Log",    "Fern_Wide",     "Alien_Spore_Cluster"};
                    Prop(p, nature[(x * 13 + y * 7) % 7], (x + y) * .71f, 40);
                }
            }
            for (int edge = 0; edge < 4; ++edge)
            {
                const Vec2 p = edge == 0   ? Vec2(48, 7440)
                               : edge == 1 ? Vec2(14832, 7440)
                               : edge == 2 ? Vec2(7440, 48)
                                           : Vec2(7440, 14832);
                Actor& boundary = c.scene.Create("Village.Boundary", ActorLayer::World, p, c.root.Id());
                c.scene.SetCollider(boundary.Id(), edge < 2 ? Vec2(48, 7440) : Vec2(7440, 48), true);
            }
        }

      private:
        LevelEnvironmentContext c;
        Color tone;

        Vec2 Project(Vec2 p) const
        {
            p = p + c.scene.DrawingParentOffset() - c.camera;
            return {640 + (p.x - p.y) * .8f, 435 + (p.x + p.y) * .4f};
        }

        void Road(Vec2 from, Vec2 to)
        {
            const Vec2 delta = to - from;
            const float length = std::sqrt(delta.x * delta.x + delta.y * delta.y);
            const int chunks = std::max(1, int(std::ceil(length / 576.f)));
            const float span = length / chunks;
            for (int chunk = 0; chunk < chunks; ++chunk)
            {
                const Vec2 position = from + delta * ((chunk + .5f) / chunks);
                Actor& road = c.scene.Create("Village.Road", ActorLayer::GroundDetail, position, c.root.Id());
                road.renderHalfSize = {(span + 288) * .4f + 20, (span + 288) * .2f + 60};
                road.draw = [this, span, delta](const Actor& actor)
                {
                    ResourcePose pose;
                    pose.units = 48;
                    pose.height = 4;
                    pose.stretch = {1, span / 576};
                    pose.yaw = std::atan2(delta.x, delta.y);
                    pose.shadow = false;
                    c.renderer.Mesh("Road_Path_12m", Project(actor.position), pose);
                };
            }
        }

        void Prop(Vec2 position, std::string model, float yaw, float units)
        {
            Actor& actor = c.scene.Create("Resource." + model, ActorLayer::World, position, c.root.Id());
            actor.renderHalfSize = {260, 350};
            if (model.compare(0, 7, "Jungle_") == 0 || model.compare(0, 5, "Rock_") == 0 || model == "Fallen_Log")
                c.scene.SetCircleCollider(actor.Id(), model.compare(0, 5, "Rock_") == 0 ? 36.f : 22.f, true);
            if (model == "Fence_2m")
                c.scene.SetCollider(actor.Id(),
                                    {48 * std::abs(std::cos(yaw)) + 6 * std::abs(std::sin(yaw)),
                                     48 * std::abs(std::sin(yaw)) + 6 * std::abs(std::cos(yaw))},
                                    true);
            actor.draw = [this, model, yaw, units](const Actor& actor)
            {
                ResourcePose pose;
                pose.units = units;
                pose.yaw = yaw;
                pose.seconds = c.time;
                pose.wind = model.compare(0, 7, "Jungle_") == 0 || model.compare(0, 5, "Fern_") == 0 ? 1.f : 0.f;
                c.renderer.Mesh(model, Project(actor.position), pose);
            };
        }

        void Facility(Vec2 position, std::string model, std::wstring label)
        {
            Actor& actor = c.scene.Create("Village.Facility", ActorLayer::World, position, c.root.Id());
            const ResourceBounds bounds = c.renderer.MeshBounds(model);
            const Vec2 minimum = bounds.minimum * 48, maximum = bounds.maximum * 48;
            const Vec2 center = (minimum + maximum) * .5f;
            const Vec2 half = (maximum - minimum) * .5f;
            const float reach =
                std::max(std::abs(minimum.x), std::abs(maximum.x)) + std::max(std::abs(minimum.y), std::abs(maximum.y));
            actor.renderHalfSize = {reach * .8f + 40, reach * .4f + bounds.height * 48 + 40};
            Actor& footprint = c.scene.Create("Village.FacilityFootprint", ActorLayer::World, center, actor.Id());
            c.scene.SetCollider(footprint.Id(), half, true);
            // The supplied courtyard patch joins foundations to the meadow without
            // adding per-tile draws. It remains a scene-owned ground actor.
            Actor& courtyard = c.scene.Create("Village.Courtyard", ActorLayer::GroundDetail,
                                              position + Vec2(0, maximum.y + 72), c.root.Id());
            courtyard.renderHalfSize = {340, 180};
            courtyard.draw = [this](const Actor& node)
            {
                ResourcePose pose;
                pose.shadow = false;
                pose.height = 2;
                c.renderer.Mesh("Ground_Blend_Patch_8m", Project(node.position), pose);
            };
            const Color tint = tone;
            actor.draw = [this, model, label, tint, bounds](const Actor& actor)
            {
                const Vec2 p = Project(actor.position);
                ResourcePose pose;
                // Keep source material colors legible; village identity is a subtle tint.
                pose.tint = Color(.85f + tint.r * .15f, .85f + tint.g * .15f, .85f + tint.b * .15f);
                const Vec2 delta = c.player - actor.WorldPosition();
                const Vec2 playerScreen = Project(c.player - c.scene.DrawingParentOffset());
                if (std::abs(p.x - playerScreen.x) < actor.renderHalfSize.x && p.y > playerScreen.y &&
                    p.y < playerScreen.y + bounds.height * 48)
                    pose.tint.a = .32f;
                c.renderer.Mesh(model, p, pose);
                c.renderer.SoftEllipse(p + Vec2(0, -35), 30, 19, Color(1.6f, .96f, .36f, .12f));
                if (!label.empty() && delta.x * delta.x + delta.y * delta.y < 640 * 640)
                    c.renderer.Text(p.x - 105, p.y - bounds.height * 48 - 40, label, Color(.94f, .79f, .5f), .7f);
            };
        }
    };
} // namespace

LevelDefinition MakeVillageDefinition()
{
    LevelDefinition definition;
    definition.safeVillage = true;
    definition.linkedVillages = true;
    definition.id = "kadaku_village";
    definition.title = L"카다쿠 변경 · 다섯 마을";
    definition.description = L"주민의 의뢰와 보급을 준비한 뒤 동쪽 출격장에서 E로 전장에 출발하십시오.";
    definition.transportPosition = VillageLayout::Landing();
    for (int town = 0; town < VillageLayout::Count; ++town)
    {
        const Vec2 half(VillageLayout::SafeHalfSize, VillageLayout::SafeHalfSize);
        definition.monitorRegions.push_back({VillageLayout::Id(town), VillageLayout::Name(town),
                                             VillageLayout::Center(town) - half, VillageLayout::Center(town) + half});
    }
    definition.createEnvironment = [](LevelEnvironmentContext context)
    {
        return std::unique_ptr<LevelEnvironment>(new VillageEnvironment(context));
    };
    return definition;
}
