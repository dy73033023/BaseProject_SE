#include "stdafx.h"
#include "LevelOneGame.h"
#include "MapViewport.h"
#include "Profiler.h"
#include "VillageEnvironment.h"
#include <algorithm>
#include <cmath>

MapViewport LevelOneGame::MapWindow(bool local, Vec2 origin, Vec2 extent) const
{
    const float worldSize = map.Width * map.CellSize;
    return MapViewport::Around(player, worldSize, local ? 3600.f : worldSize, origin, extent);
}

void LevelOneGame::DrawMapLayer(const MapViewport& view, bool detailed)
{
    PROFILE_SCOPE("render.map_layer");
    renderer.Rect(view.origin.x, view.origin.y, view.extent.x, view.extent.y, Color(.18f, .25f, .23f));
    for (const auto& span : minimapWalls)
    {
        Vec2 topLeft, size;
        if (view.Clip({span.x * map.CellSize, span.y * map.CellSize},
                      {(span.x + span.length) * map.CellSize, (span.y + 1) * map.CellSize}, topLeft, size))
            renderer.Rect(topLeft.x, topLeft.y, size.x, size.y, Color(.065f, .1f, .1f));
    }
    int markers = 0;
    const auto marker = [&](Vec2 position, float radius, Color tint)
    {
        if (!view.Contains(position, radius))
            return;
        const Vec2 point = view.Project(position);
        renderer.Rect(point.x - radius, point.y - radius, radius * 2, radius * 2, tint);
        ++markers;
    };
    for (const Enemy& enemy : enemies)
        if (enemy.health > 0)
            marker(enemy.WorldPosition(), enemy.elite ? 2.5f : 1.5f, Color(1, .3f, .19f));
    for (const Outpost& outpost : outposts)
        marker(outpost.WorldPosition(), 2.5f, outpost.secured ? Color(.2f, .85f, .7f) : Color(.93f, .71f, .35f));
    for (const Item& item : items)
        if (item.kind == ItemKind::Salvage)
            marker(item.WorldPosition(), 1.5f, Color(.85f, .5f, 1));
    for (const NpcActor& npc : npcs)
    {
        const bool service = npc.role != NpcRole::Resident;
        const float radius = service ? (detailed ? 4.f : 2.f) : 1.f;
        marker(npc.WorldPosition(), radius, service ? npc.Tint() : Color(.5f, .6f, .58f));
        if (npc.role == NpcRole::Medic && view.Contains(npc.WorldPosition(), radius + 1))
        {
            const Vec2 point = view.Project(npc.WorldPosition());
            renderer.Rect(point.x - radius, point.y - .7f, radius * 2, 1.4f, Color(.15f, .23f, .21f));
            renderer.Rect(point.x - .7f, point.y - radius, 1.4f, radius * 2, Color(.15f, .23f, .21f));
        }
    }
    marker(checkpoint, 3, Color(.3f, .7f, 1));
    marker(transportPosition, 4, Color(.2f, 1, 1));
    const GuideTarget guide = CurrentGuide();
    if (guide.located && view.Contains(guide.position, 5))
    {
        const Vec2 point = view.Project(guide.position);
        renderer.Quad(point + Vec2(0, -5), point + Vec2(5, 0), point + Vec2(0, 5), point + Vec2(-5, 0),
                      Color(1, .75f, .3f));
    }
    if (view.Contains(player, 4))
    {
        const Vec2 point = view.Project(player);
        renderer.Ellipse(point, 4, 4, Color(.025f, .04f, .04f));
        renderer.Ellipse(point, 2.5f, 2.5f, Color(1, 1, 1));
    }
    PROFILE_COUNT("render.map_visible_marker_count", markers);
}

void LevelOneGame::DrawMinimap()
{
    PROFILE_SCOPE("render.minimap");
    renderer.Rect(1088, 12, 164, 187, Color(.018f, .03f, .03f, .96f));
    renderer.Rect(1088, 12, 164, 2, Color(.93f, .71f, .35f));
    DrawMapLayer(MapWindow(definition.linkedVillages, {1100, 24}, {140, 140}), false);
    renderer.Text(1101, 173, definition.linkedVillages ? L"주변 시설 · M 지도" : L"전장 신호 · M 지도",
                  Color(.51f, .62f, .6f), .6f);
}

void LevelOneGame::DrawLocalMapPanel()
{
    PROFILE_SCOPE("render.local_map_panel");
    const MapViewport view = MapWindow(true, {185, 190}, {370, 370});
    DrawMapLayer(view, true);
    renderer.Text(680, 195, L"가까운 담당 주민 · 실제 위치", Color(.93f, .71f, .35f), .85f);
    for (int role = 0; role < 5; ++role)
    {
        const NpcActor* contact = nullptr;
        float best = 1e30f;
        for (const NpcActor& npc : npcs)
        {
            if (int(npc.role) != role || !view.Contains(npc.WorldPosition(), 5))
                continue;
            const Vec2 delta = npc.WorldPosition() - player;
            const float squared = delta.x * delta.x + delta.y * delta.y;
            if (squared < best)
            {
                best = squared;
                contact = &npc;
            }
        }
        const float y = 240.f + role * 59.f;
        if (!contact)
            continue;
        const Color tint = contact->Tint();
        renderer.Rect(680, y + 4, 8, 8, tint);
        renderer.Text(700, y,
                      std::wstring(contact->RoleName()) + L" · " + contact->displayName + L" · " +
                          std::to_wstring(int(std::sqrt(best) / 48)) + L" m",
                      tint, .73f);
        renderer.Text(700, y + 25, contact->workplace, Color(.51f, .62f, .6f), .65f);
    }
    renderer.Text(140, 590, L"흰 점: 나 · 금색 마름모: 추적 목표 · 청록: 수송 · 빨강: 적 · 보라: 회수 물자",
                  Color(.85f, .88f, .83f), .67f);
    if (npcs.size() == 0)
        renderer.Text(680, 270, L"주민이 없는 전장입니다. E 수송으로 귀환하십시오.", Color(.85f, .88f, .83f), .65f);
}
