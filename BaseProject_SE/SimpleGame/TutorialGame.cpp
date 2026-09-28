#include "stdafx.h"
#include "TutorialGame.h"
#include "Profiler.h"
#include <algorithm>
#include <cmath>

namespace
{
    const float PI = 3.14159265f;
    const Vec2 Start(500, 5100), Beacon(1000, 5150), Wreck(1800, 4600), Gate(4700, 4500), Armory(4700, 3500),
        Launcher(4700, 1600), Lift(4950, 1150), Console(5000, 650);

    float Length(Vec2 a)
    {
        return std::sqrt(a.x * a.x + a.y * a.y);
    }

    Vec2 Unit(Vec2 a)
    {
        float d = Length(a);
        return d > .001f ? a * (1 / d) : Vec2();
    }

    float Clamp(float x, float a, float b)
    {
        return std::max(a, std::min(x, b));
    }

    float SegmentDistance(Vec2 p, Vec2 a, Vec2 b)
    {
        Vec2 d = b - a;
        float q = d.x * d.x + d.y * d.y;
        float t = q > .001f ? Clamp(((p.x - a.x) * d.x + (p.y - a.y) * d.y) / q, 0, 1) : 0;
        return Length(p - (a + d * t));
    }
} // namespace

class TutorialEnvironment final : public LevelEnvironment
{
  public:
    explicit TutorialEnvironment(LevelEnvironmentContext context)
        : r(context.renderer), scene(context.scene), sceneryRoot(context.root), map(context.map),
          player(context.player), camera(context.camera), time(context.time), environmentAtlas(context.environmentAtlas)
    {
        props.added = [this](Prop& prop)
        {
            scene.SetCircleCollider(prop.Id(), prop.radius, true);
            prop.renderHalfSize = {220, 300};
            const ActorId owner = prop.Id();
            Actor& shadow = scene.Create("Prop.Shadow", ActorLayer::Shadows, {}, owner);
            shadow.renderHalfSize = {300, 300};
            shadow.draw = [this, owner](const Actor&)
            {
                const Prop* caster = static_cast<const Prop*>(scene.Find(owner));
                if (caster)
                    DrawPropShadow(*caster);
            };
        };
        props.draw = [this](const Prop& prop)
        {
            DrawProp(prop);
        };
    }

    void Build() override;

  private:
    struct Prop : Actor
    {
        float radius, height;
        int kind;

        Prop(Vec2 p, float radius, float height, int kind) : Actor(p), radius(radius), height(height), kind(kind)
        {
        }
    };

    Renderer& r;
    SceneGraph& scene;
    Actor& sceneryRoot;
    LevelMap& map;
    const Vec2& player;
    const Vec2& camera;
    const float& time;
    GLuint environmentAtlas;
    std::mt19937 random{40};
    ActorCollection<Prop> props{scene, sceneryRoot.Id(), "EnvironmentProp", ActorLayer::World};
    float Random(float a, float b);
    Vec2 Project(Vec2 p, float h = 0) const;
    void Box(Vec2 p, float sx, float sy, float height, Color c);
    void BuildTerrainActors();
    void BuildScene();
    void DrawProp(const Prop& prop);
    void DrawPropShadow(const Prop& prop);
    void DrawFixture(int kind, Vec2 position);
    void DrawEffects();
    void DrawFire(Vec2 position);
};

void TutorialEnvironment::Build()
{
    PROFILE_SCOPE("level.build_environment");
    props.clear();
    scene.DestroyChildren(sceneryRoot.Id());
    scene.CollectGarbage();
    random.seed(40);
    map.Configure(100, 60, Start);
    const Vec2 route[] = {Start, Beacon, Wreck, Gate, Armory, Launcher, Lift, Console};
    for (int i = 0; i < 1300; ++i)
    {
        Vec2 p(Random(100, 5900), Random(100, 5900));
        float nearest = 99999;
        for (int j = 0; j < 7; ++j)
            nearest = std::min(nearest, SegmentDistance(p, route[j], route[j + 1]));
        if (nearest < 160 || Length(p - Console) < 520 || Length(p - Launcher) < 330)
            continue;
        int kind = i % 9 == 0 ? 2 : (i % 4 == 0 ? 1 : 0);
        props.push_back({p, kind == 2 ? 45.f : kind == 1 ? 33.f : 23.f, Random(90, 190), kind});
    }
    for (int i = 0; i < 9; ++i)
    {
        props.push_back({{4330, 700 + i * 140.f}, 40, 185, 2});
        props.push_back({{5350, 700 + i * 140.f}, 40, 185, 2});
    }
    BuildScene();
}

float TutorialEnvironment::Random(float a, float b)
{
    return std::uniform_real_distribution<float>(a, b)(random);
}

Vec2 TutorialEnvironment::Project(Vec2 p, float h) const
{
    Vec2 q = p + scene.DrawingParentOffset() - camera;
    return {640 + (q.x - q.y) * .8f, 435 + (q.x + q.y) * .4f - h};
}

void TutorialEnvironment::Box(Vec2 p, float sx, float sy, float height, Color c)
{
    Vec2 a = Project(p + Vec2(-sx, -sy)), b = Project(p + Vec2(sx, -sy)), d = Project(p + Vec2(-sx, sy)),
         e = Project(p + Vec2(sx, sy));
    Vec2 h(0, -height);
    Color base(c.r * 3.2f, c.g * 3.2f, c.b * 3.2f, c.a);
    r.MaterialQuad(d, e, e + h, d + h, {0, 0}, {sx * 2, 0}, {sx * 2, height}, {0, height}, 3, base.Shade(.63f));
    r.MaterialQuad(b, e, e + h, b + h, {0, 0}, {sy * 2, 0}, {sy * 2, height}, {0, height}, 3, base.Shade(.83f));
    r.MaterialQuad(a + h, b + h, e + h, d + h, p + Vec2(-sx, -sy), p + Vec2(sx, -sy), p + Vec2(sx, sy),
                   p + Vec2(-sx, sy), 3, base);
    r.Line(d + h, e + h, 1, {.45f, .49f, .41f, c.a});
    r.Line(b + h, e + h, 1, {.42f, .45f, .39f, c.a});
}

void TutorialEnvironment::BuildTerrainActors()
{
    PROFILE_SCOPE("level.build_terrain");
    scene.Create("Backdrop", ActorLayer::Background, {}, sceneryRoot.Id()).draw = [this](const Actor&)
    {
        r.Rect(0, 0, 1280, 800, {.085f, .13f, .10f});
    };
    for (int y = 0; y < 60; ++y)
    {
        for (int x = 0; x < 60; ++x)
        {
            Actor& tile =
                scene.Create("GroundTile", ActorLayer::Ground, {x * 100.f + 50, y * 100.f + 50}, sceneryRoot.Id());
            tile.renderHalfSize = {150, 100};
            tile.draw = [this, x, y](const Actor& actor)
            {
                Vec2 p = actor.position, s = Project(p);
                if (s.x < -150 || s.x > 1430 || s.y < -100 || s.y > 900)
                    return;
                bool facility = p.y < 4000 && p.x > 4280 && p.x < 5400;
                Vec2 a = p + Vec2(-50, -50), b = p + Vec2(50, -50), c = p + Vec2(50, 50), d = p + Vec2(-50, 50);
                r.MaterialQuad(Project(a), Project(b), Project(c), Project(d), a, b, c, d, facility ? 2 : 0, {1, 1, 1});
                unsigned hash = (x * 73856093u) ^ (y * 19349663u);
                float noise = (hash % 100) / 100.f;
                if (!facility && hash % 7 == 0)
                {
                    // Thin wet depressions have moving specular ripples rather than opaque blue disks.
                    r.SoftEllipse(s, 48 + noise * 25, 17, {.055f, .15f, .145f, .60f});
                    for (int k = 0; k < 3; ++k)
                    {
                        float wave = std::fmod(time * .6f + k * .32f + noise, 1.f);
                        r.Line(s + Vec2(-30 + wave * 15, k * 4.f), s + Vec2(20 - wave * 7, k * 4.f), 1,
                               {.36f, .53f, .46f, (1 - wave) * .28f});
                    }
                }
            };
        }
    }
    const Vec2 route[] = {Start, Beacon, Wreck, Gate, Armory, Launcher, Lift, Console};
    for (int j = 0; j < 7; ++j)
    {
        const Vec2 direction = Unit(route[j + 1] - route[j]), normal(-direction.y, direction.x);
        const float distance = Length(route[j + 1] - route[j]);
        for (float d = 0; d < distance; d += 90)
        {
            const float segmentLength = std::min(90.f, distance - d);
            scene.Create("RoadSegment", ActorLayer::GroundDetail, route[j] + direction * d, sceneryRoot.Id()).draw =
                [this, direction, normal, segmentLength, d](const Actor& actor)
            {
                Vec2 a = actor.position, b = a + direction * segmentLength, s = Project(a);
                if (s.x < -230 || s.x > 1510 || s.y < -170 || s.y > 1000)
                    return;
                for (int edge = 0; edge < 3; ++edge)
                {
                    float width = edge == 0 ? 105 : edge == 1 ? 91 : 77;
                    Color tint(1.05f, 1.f, .93f, edge == 0 ? .12f : edge == 1 ? .35f : 1.f);
                    Vec2 q0 = a - normal * width, q1 = b - normal * width, q2 = b + normal * width,
                         q3 = a + normal * width;
                    r.MaterialQuad(Project(q0), Project(q1), Project(q2), Project(q3), q0, q1, q2, q3,
                                   a.y < 4100 ? 2 : 1, tint);
                }
                if (int(d / 90) % 3 == 0)
                {
                    Vec2 lamp = Project(a + normal * 95);
                    r.SoftEllipse(lamp, 22, 12, {1.4f, .74f, .21f, .2f});
                    r.Rect(lamp.x - 2, lamp.y - 3, 4, 3, {1.5f, 1, .38f});
                }
            };
        }
    }
    for (int x = 80; x < 6000; x += 120)
    {
        Actor& barrier = scene.Create("BarrierSegment", ActorLayer::GroundDetail, {float(x), 4200}, sceneryRoot.Id());
        scene.SetCollider(barrier.Id(), {60, 35}, true);
        barrier.collisionEnabled = [this, x]
        {
            return x <= 4350 || x >= 5050;
        };
        barrier.draw = [this, x](const Actor& actor)
        {
            if (x > 4350 && x < 5050)
                return;
            Vec2 p = actor.position, s = Project(p);
            if (s.x < -130 || s.x > 1410 || s.y < -100 || s.y > 970)
                return;
            if (x > 4350 && x < 5050)
            {
                r.SoftEllipse(s, 65, 22, {.055f, .017f, .026f, .8f});
                for (int k = 0; k < 4; ++k)
                {
                    r.Ellipse(s + Vec2(k * 12.f - 20, -20 - k * 8.f), 17, 35, {.26f, .16f, .20f});
                    r.Line(s + Vec2(k * 12.f - 20, 0), s + Vec2(k * 12.f - 24, -58), 2, {.43f, .28f, .29f});
                }
            }
            else
            {
                r.Line(Project(p - Vec2(60, 0)), Project(p + Vec2(60, 0)), 8, {.27f, .29f, .23f});
                r.Line(s, s + Vec2(0, -60), 4, {.28f, .33f, .27f});
            }
        };
    }
}

void TutorialEnvironment::DrawPropShadow(const Prop& p)
{
    PROFILE_SCOPE("render.environment_shadow");

    Vec2 s = Project({});
    if (s.x < -250 || s.x > 1450 || s.y < -160 || s.y > 950)
        return;
    float length = p.height * .5f;
    if (environmentAtlas)
    {
        int col = p.kind == 0 ? int(p.position.x) % 2 : p.kind == 1 ? 2 : 0, row = p.kind == 2 ? 1 : 0;
        r.SpriteShadow(environmentAtlas, s, p.kind == 0 ? 130.f : 100.f, length, col, row, 4, 2, .38f);
    }
    for (int j = 0; j < 5; ++j)
    {
        float t = j / 4.f;
        r.SoftEllipse(s + Vec2(length * t, length * t * .36f), p.radius * (1.1f + t * .35f) + 10, 11 + t * 8,
                      {.006f, .012f, .010f, .12f});
    }
    r.SoftEllipse(s, p.radius * 1.4f, 16, {.005f, .01f, .008f, .55f});
}

void TutorialEnvironment::DrawProp(const Prop& prop)
{
    PROFILE_SCOPE("render.environment_prop");
    Vec2 s = Project(prop.position);
    if (s.x < -220 || s.x > 1500 || s.y < -100 || s.y > 1100)
        return;
    float alpha =
        Length(prop.position - player) < 180 && prop.position.x + prop.position.y > player.x + player.y ? .28f : 1.f;
    if (environmentAtlas)
    {
        int col = prop.kind == 0 ? (int(prop.position.x) % 2) : prop.kind == 1 ? 2 : 0, row = prop.kind == 2 ? 1 : 0;
        float height = prop.kind == 0 ? prop.height + 95 : prop.kind == 1 ? 135 : 235;
        float sway = prop.kind == 0 ? std::sin(time * 1.15f + prop.position.y * .01f) * 2.2f : 0;
        r.Sprite(environmentAtlas, s + Vec2(-height * .5f + sway, -height * .89f), {height, height}, col, row, 4, 2,
                 {.91f, .98f, .90f, alpha});
        if (prop.kind == 2)
        {
            Vec2 light = s + Vec2(0, -85);
            r.SoftEllipse(light, 33, 28, {1.7f, .64f, .11f, .18f});
            r.Ellipse(light, 2, 4, {2, 1, .22f});
        }
        return;
    }
    if (prop.kind == 0)
    {
        r.Ellipse(s + Vec2(30, 3), 40, 12, {0, 0, 0, .23f});
        r.Line(s, s + Vec2(-8, -prop.height), 13, {.075f, .09f, .07f, alpha});
        for (int j = 0; j < 5; ++j)
        {
            float side = j % 2 ? 1.f : -1.f;
            float y = -prop.height + j * 19;
            r.Triangle(s + Vec2(-8, y - 40), s + Vec2(side * (55 - j * 6.f), y + 26), s + Vec2(0, y + 9),
                       {.08f + j * .008f, .15f + j * .009f, .12f, alpha});
        }
        r.Line(s + Vec2(-8, -prop.height), s + Vec2(26, -prop.height + 55), 2, {.18f, .24f, .13f, alpha});
    }
    else if (prop.kind == 1)
    {
        Box(prop.position, prop.radius, prop.radius * .65f, prop.height * .3f, {.22f, .25f, .22f, alpha});
    }
    else
    {
        Box(prop.position, prop.radius, prop.radius, 20, {.23f, .25f, .22f, alpha});
        Box(prop.position, prop.radius * .60f, prop.radius * .60f, prop.height, {.28f, .30f, .27f, alpha});
        Vec2 top = Project(prop.position, prop.height);
        r.Triangle(top + Vec2(-30, 0), top + Vec2(30, 0), top + Vec2(0, -55), {.25f, .27f, .25f, alpha});
        r.Line(s + Vec2(0, -35), s + Vec2(0, -prop.height + 15), 4, {.055f, .075f, .072f, alpha});
        r.Ellipse(s + Vec2(0, -prop.height + 20), 5, 8, {.75f, .28f, .08f, alpha});
    }
}

void TutorialEnvironment::DrawFixture(int kind, Vec2 position)
{
    PROFILE_SCOPE("render.fixture");
    if (kind == 3)
    {
        Vec2 s = Project(position);
        if (s.x > -400 && s.x < 1680 && s.y > -150 && s.y < 1100)
        {
            Box(position + Vec2(50, 0), 145, 42, 40, {.16f, .19f, .19f});
            Box(position + Vec2(80, 0), 40, 130, 22, {.19f, .22f, .22f});
            Box(position + Vec2(-10, -10), 50, 36, 72, {.17f, .20f, .20f});
            for (int side : {-1, 1})
            {
                Vec2 engine = Project(position + Vec2(100, side * 105.f), 35);
                r.Ellipse(engine, 25, 15, {.07f, .095f, .10f});
                r.Ellipse(engine, 17, 10, {.17f, .20f, .20f});
                r.Ellipse(engine, 10, 7, {.022f, .034f, .036f});
                r.Line(engine + Vec2(-18, -10), engine + Vec2(18, -10), 2, {.39f, .44f, .41f});
            }
            r.Quad(s + Vec2(-54, -84), s + Vec2(-12, -91), s + Vec2(-6, -70), s + Vec2(-49, -62), {.075f, .22f, .23f});
            for (int i = 0; i < 6; ++i)
                r.Line(s + Vec2(-42 + i * 13.f, -39), s + Vec2(-35 + i * 13.f, -50), 2, {.40f, .35f, .24f});

            Box(position + Vec2(-20, 15), 14, 22, 20, {.43f, .48f, .22f});
        }
    }
    if (kind == 4)
    {
        Vec2 s = Project(position);
        if (s.x > -150 && s.x < 1430 && s.y > -100 && s.y < 1000)
        {
            if (environmentAtlas)
                r.Sprite(environmentAtlas, s + Vec2(-75, -128), {150, 150}, 3, 1, 4, 2, {.85f, .8f, .9f});
            else
                r.Ellipse(s + Vec2(0, -25), 24, 35, {.27f, .13f, .20f});
            r.SoftEllipse(s + Vec2(0, -45), 40, 35, Color(.16f, .6f, .32f, .2f));
        }
    }
    if (kind == 5)
    {
        Vec2 s = Project(position);
        if (s.x > -350 && s.x < 1630 && s.y > -250 && s.y < 1150)
        {
            Box(position + Vec2(0, -100), 140, 140, 20, {.29f, .31f, .28f});
            Box(position + Vec2(0, -100), 70, 70, 55, {.22f, .27f, .26f});
            Vec2 rocket = Project(position + Vec2(0, -100));
            float rise = 0;
            r.Rect(rocket.x - 22, rocket.y - 210 - rise, 44, 156, {.49f, .52f, .45f});
            r.Rect(rocket.x - 18, rocket.y - 210 - rise, 8, 156, {.64f, .66f, .56f});
            r.Rect(rocket.x + 12, rocket.y - 210 - rise, 9, 156, {.25f, .30f, .27f});
            r.Triangle(rocket + Vec2(-22, -210 - rise), rocket + Vec2(22, -210 - rise), rocket + Vec2(0, -256 - rise),
                       {.63f, .66f, .55f});
            for (int i = 0; i < 4; ++i)
                r.Rect(rocket.x - 23, rocket.y - 82 - i * 35 - rise, 46, 4, {.21f, .25f, .22f});
            for (int side : {-1, 1})
            {
                Vec2 rail = rocket + Vec2(side * 57.f, 0);
                r.Line(rail, rail + Vec2(0, -235), 6, {.24f, .30f, .28f});
                for (int i = 0; i < 6; ++i)
                    r.Line(rail + Vec2(-11, -i * 35.f), rail + Vec2(11, -i * 35.f), 3, {.34f, .40f, .34f});
            }
            Box(position + Vec2(40, 30), 26, 26, 42, {.24f, .30f, .27f});
            r.Rect(s.x + 2, s.y - 20, 25, 10, Color(.2f, 1.6f, .65f));
        }
    }

    if (kind == 7)
    {
        Vec2 s = Project(position);
        if (s.x > -180 && s.x < 1460 && s.y > -100 && s.y < 1000)
        {

            if (environmentAtlas)
                r.Sprite(environmentAtlas, s + Vec2(-85, -82), {125, 125}, 1, 1, 4, 2);
            {
                r.Line(s + Vec2(-10, -20), s + Vec2(36, -32), 10, {.26f, .32f, .29f});
                r.SoftEllipse(s + Vec2(10, -20), 45, 20, {.8f, .71f, .35f, .2f});
            }
        }
    }
    if (kind == 8)
    {
        Vec2 s = Project(position);
        if (s.x > -230 && s.x < 1510 && s.y > -200 && s.y < 1050)
        {
            Box(position, 90, 90, 10, {.27f, .31f, .28f});
            for (int i = -3; i <= 3; ++i)
                r.Line(Project(position + Vec2(-80, i * 23.f), 12), Project(position + Vec2(80, i * 23.f), 12), 2,
                       {.10f, .14f, .13f});
            for (int side : {-1, 1})
                r.Line(Project(position + Vec2(side * 90.f, -90)), Project(position + Vec2(side * 90.f, -90), 180), 6,
                       {.32f, .36f, .29f});
        }
    }
    if (kind == 9)
    {
        Vec2 s = Project(position);
        if (s.x > -220 && s.x < 1500 && s.y > -200 && s.y < 1050)
        {
            Box(position + Vec2(0, -30), 95, 65, 12, {.28f, .32f, .28f});
            Box(position + Vec2(25, -20), 40, 30, 60, {.21f, .27f, .24f});
            r.Quad(s + Vec2(-5, -80), s + Vec2(50, -68), s + Vec2(50, -40), s + Vec2(-5, -52), {.075f, .40f, .24f});
            for (int i = 0; i < 5; ++i)
                r.Line(s + Vec2(1, -70 + i * 4.f), s + Vec2(38 - i * 4.f, -62 + i * 4.f), 1, {.43f, 1.35f, .67f});
            r.SoftEllipse(s + Vec2(18, -55), 80, 60, {.12f, .74f, .38f, .17f});
            if (environmentAtlas)
                r.Sprite(environmentAtlas, s + Vec2(-150, -85), {125, 125}, 1, 1, 4, 2);
        }
    }
}

void TutorialEnvironment::DrawEffects()
{
    PROFILE_SCOPE("render.weather");
    for (int i = 0; i < 8; ++i)
    {
        float x = std::fmod(i * 211.f + time * (5 + i % 3), 1500.f) - 100;
        r.SoftEllipse({x, 190 + float((i * 131) % 550)}, 250, 45, {.42f, .50f, .42f, .055f});
    }
    // Restrained rain and ground splash rings.
    for (int i = 0; i < 75; ++i)
    {
        float x = std::fmod(i * 127.f + time * 70, 1300.f), y = std::fmod(i * 193.f + time * 410, 850.f);
        r.Line({x, y}, {x - 4, y + 11}, 1, {.64f, .73f, .68f, .13f});
    }
    for (int i = 0; i < 22; ++i)
    {
        float age = std::fmod(time * .8f + i * .137f, 1.f);
        Vec2 p = {float((i * 137) % 1250), float(270 + (i * 93) % 390)};
        r.SoftEllipse(p, 3 + age * 13, 1 + age * 4, {.64f, .72f, .62f, (1 - age) * .12f});
    }
    // Canopy light breaks: broad low-opacity shafts, composited before bloom.
    for (int i = 0; i < 4; ++i)
    {
        float x = 130 + i * 350.f + std::sin(time * .08f) * 25;
        r.Quad({x - 150, 0}, {x - 105, 0}, {x + 240, 680}, {x + 90, 680}, {.64f, .72f, .47f, .025f});
    }
}

void TutorialEnvironment::BuildScene()
{
    BuildTerrainActors();
    const Vec2 positions[] = {Wreck, Gate, Launcher, Armory, Lift, Console};
    const int kinds[] = {3, 4, 5, 7, 8, 9};
    const char* names[] = {"Wreck", "OrganicGate", "Launcher", "Armory", "Lift", "Console"};
    for (int i = 0; i < 6; ++i)
    {
        const int kind = kinds[i];
        Actor& fixture = scene.Create(names[i], ActorLayer::World, positions[i], sceneryRoot.Id());
        fixture.draw = [this, kind](const Actor& actor)
        {
            DrawFixture(kind, actor.position);
        };
        if (kind == 3)
        {
            scene.Create("Wreck.Fire", ActorLayer::Effects, {100, -30}, fixture.Id()).draw = [this](const Actor& actor)
            {
                DrawFire(actor.position);
            };
        }
        if (kind == 3 || kind == 7)
        {
            const Vec2 local = kind == 3 ? Vec2(-60, 65) : Vec2(35, 15);
            scene.Create("FallenMarine", ActorLayer::World, local, fixture.Id()).draw = [this](const Actor& actor)
            {
                const Vec2 s = Project(actor.position);
                r.Ellipse(s, 25, 10, {.12f, .13f, .14f});
                r.Rect(s.x - 30, s.y - 9, 15, 12, {.32f, .34f, .33f});
            };
        }
        if (kind == 3 || kind == 5)
        {
            scene.Create("Fixture.Shadow", ActorLayer::Shadows, {}, fixture.Id()).draw =
                [this, kind](const Actor& actor)
            {
                const Vec2 s = Project(actor.position);
                r.SoftEllipse(s + (kind == 3 ? Vec2(45, 18) : Vec2(40, 10)), kind == 3 ? 180.f : 160.f,
                              kind == 3 ? 56.f : 48.f, {0, .007f, .008f, kind == 3 ? .75f : .58f});
            };
        };
    }
    scene.Create("Weather", ActorLayer::Atmosphere, {}, sceneryRoot.Id()).draw = [this](const Actor&)
    {
        DrawEffects();
    };
    scene.CollectGarbage();
}

void TutorialEnvironment::DrawFire(Vec2 position)
{
    PROFILE_SCOPE("render.fire");
    // World-anchored fire, smoke and steam. Camera movement does not drag their sources.
    Vec2 fire = Project(position);
    if (fire.x > -200 && fire.x < 1480 && fire.y > -100 && fire.y < 1000)
    {
        r.SoftEllipse(fire, 150, 95, {2.5f, .88f, .12f, .16f});
        for (int i = 0; i < 15; ++i)
        {
            float age = std::fmod(time * .65f + i * .173f, 1.f);
            float dx = std::sin(i * 3.7f + time) * 15;
            r.SoftEllipse(fire + Vec2(dx + age * 35, -age * 190), 18 + age * 60, 25 + age * 45,
                          {.14f, .16f, .15f, (1 - age) * .13f});
        }
        for (int i = 0; i < 9; ++i)
        {
            float flame = std::sin(time * 8 + i) * 7;
            Vec2 f = fire + Vec2(i * 5.f - 20, 0);
            r.Triangle(f + Vec2(-8, 0), f + Vec2(8, 0), f + Vec2(3, -35 - flame), {2.1f, .72f, .12f, .8f});
        }
    }
}

namespace
{
    LevelDefinition TutorialDefinition()
    {
        LevelDefinition definition;
        definition.id = "kadaku_tutorial";
        definition.title = L"튜토리얼 · 카다쿠 추락 지대";
        definition.description = L"추락 지대에서 전투와 성장을 익히고 발사 시설로 전진하십시오.";
        definition.createEnvironment = [](LevelEnvironmentContext context)
        {
            return std::unique_ptr<LevelEnvironment>(new TutorialEnvironment(context));
        };
        return definition;
    }
} // namespace

TutorialGame::TutorialGame(Renderer& renderer) : LevelOneGame(renderer, 40, TutorialDefinition())
{
}
