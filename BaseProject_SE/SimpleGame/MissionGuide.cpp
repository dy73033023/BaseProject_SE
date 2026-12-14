#include "stdafx.h"
#include "LevelOneGame.h"
#include "VillageEnvironment.h"
#include "Profiler.h"
#include <algorithm>
#include <cmath>

LevelOneGame::GuideTarget LevelOneGame::CurrentGuide() const
{
    GuideTarget guide;
    if (relayDefense.Active())
    {
        const Actor* anchor = scene.Find(relayDefense.anchor);
        if (anchor)
        {
            guide.position = anchor->WorldPosition();
            guide.located = true;
            guide.title = L"선택 작전 · 통신 거점 방어";
            guide.detail = L"범위 유지 " + std::to_wstring(int(relayDefense.heldSeconds)) + L" / 30초 · 토벌 " +
                           std::to_wstring(RelayDefenseKills()) + L" / 6 · 남은 " +
                           std::to_wstring(int(std::ceil(relayDefense.remainingSeconds))) + L"초" +
                           (relayDefense.outsideSeconds > 0 ? L" · 거점 시야/범위로 복귀!" : L"");
            return guide;
        }
    }
    float best = 1e30f;
    const auto offer = [&](Vec2 position)
    {
        const Vec2 delta = position - player;
        const float squared = delta.x * delta.x + delta.y * delta.y;
        if (squared < best)
        {
            best = squared;
            guide.position = position;
            guide.located = true;
        }
    };
    if (trackedActivity == 3)
    {
        guide.title = L"탐험 · 아직 가보지 않은 마을";
        guide.detail = L"연결 도로를 따라 첫 방문 보상과 수송 경로를 개방하십시오.";
        if (!definition.linkedVillages)
        {
            guide.detail = L"마을로 귀환한 뒤 연결 도로를 탐험하십시오. E 수송";
            offer(transportPosition);
            return guide;
        }
        for (int town = 0; town < VillageLayout::Count; ++town)
            if (!activities.discovered[town])
                offer(VillageLayout::Center(town));
        if (!guide.located)
        {
            guide.title = L"탐험 · 다섯 마을의 경로 개방 완료";
            guide.detail = L"M 빠른 이동 · T 의뢰 추적 · 마을에서 F5 거점 기록";
        }
        return guide;
    }
    const int index = trackedActivity;
    const auto& contract = activities.contracts[index];
    guide.title = std::wstring(L"추적 · ") + WorldActivities::Title(index);
    if (index > 0 && contract.claimed)
    {
        guide.detail = L"보고와 보상 수령 완료 · T로 다른 의뢰나 마을 탐험 선택";
        return guide;
    }
    const bool repeat = index == 0 && contract.claimed;
    const bool report = repeat ? activities.bountyAccepted && activities.BountyProgress(kills) == 12
                               : activities.Ready(index, kills, activities.securedRelays, 3);
    const bool accept = repeat ? !activities.bountyAccepted : !contract.accepted;
    if (report || accept)
    {
        guide.detail = std::wstring(WorldActivities::Contact(index)) +
                       (report ? L"에게 E 보고 · 보상 수령 가능" : L"에게 E 대화 · 의뢰 수락");
        const NpcRole role = index == 0 ? NpcRole::Guard : index == 1 ? NpcRole::Scout : NpcRole::Engineer;
        for (const NpcActor& npc : npcs)
            if (npc.role == role)
                offer(npc.WorldPosition());
        if (!guide.located)
        {
            guide.detail = report ? L"보고 준비 완료 · E 수송으로 귀환 후 담당 주민에게 보고"
                                  : L"E 수송으로 귀환 후 담당 주민에게 의뢰 수락";
            offer(transportPosition);
        }
        return guide;
    }
    const int progress =
        repeat ? activities.BountyProgress(kills) : activities.Progress(index, kills, activities.securedRelays, 3);
    const int required = repeat ? 12 : activities.Required(index, 3);
    guide.detail = std::to_wstring(progress) + L" / " + std::to_wstring(required);
    if (index == 0)
    {
        guide.title = repeat ? L"추적 · 반복 토벌" : guide.title;
        guide.detail += L" · 황야나 전장의 티라니드 처치";
        for (const Enemy& enemy : enemies)
            if (enemy.health > 0)
                offer(enemy.WorldPosition());
    }
    else if (index == 1)
    {
        guide.detail += L" · 보급 상자 E 회수 / 제작용 물자와 공유";
        for (const Item& item : items)
            if (item.kind == ItemKind::Salvage)
                offer(item.WorldPosition());
    }
    else
    {
        guide.detail += L" · 주변 적을 제거한 뒤 통신 거점 E 복구";
        for (const Outpost& outpost : outposts)
            if (!outpost.secured)
                offer(outpost.WorldPosition());
    }
    if (!guide.located)
    {
        guide.detail += definition.safeVillage ? L" · E 전장 출격" : L" · E 귀환/재정비";
        offer(transportPosition);
    }
    return guide;
}

void LevelOneGame::DrawObjectiveGuide()
{
    PROFILE_SCOPE("render.objective_guide");
    const GuideTarget guide = CurrentGuide();
    const Color gold(.93f, .71f, .35f), white(.8f, .86f, .83f);
    renderer.Rect(20, 165, 720, 65, Color(.025f, .045f, .05f, .9f));
    renderer.Rect(20, 165, 3, 65, gold);
    renderer.Text(38, 173, guide.title, gold, .8f);
    renderer.Text(592, 175, relayDefense.Active() ? L"방어 목표 추적 중" : L"T 목표 전환", white, .62f);
    renderer.Text(38, 203, guide.detail, white, .64f);
    if (!guide.located || paused || dead || statsOpen || journalOpen || shopOpen || mapOpen || craftOpen)
        return;
    const Vec2 delta = guide.position - player;
    const float distance = std::sqrt(delta.x * delta.x + delta.y * delta.y);
    if (distance < 80)
        return;
    const Vec2 screen = CameraView::ToScreen(Project(guide.position));
    const Vec2 origin(640, 410), offset = screen - origin;
    const float fit =
        std::min(1.f, std::min(565.f / std::max(1.f, std::abs(offset.x)), 175.f / std::max(1.f, std::abs(offset.y))));
    const Vec2 marker = origin + offset * fit;
    // Marker geometry is part of the existing scene-owned HUD actor.
    renderer.Quad(marker + Vec2(0, -8), marker + Vec2(8, 0), marker + Vec2(0, 8), marker + Vec2(-8, 0), gold);
    renderer.Text(marker.x + 13, marker.y - 8, std::to_wstring(int(distance / 48)) + L" m", gold, .6f);
}

void LevelOneGame::DrawCombatFeedback()
{
    PROFILE_SCOPE("render.combat_feedback");
    if (intro || paused || dead || statsOpen || journalOpen || shopOpen || mapOpen || craftOpen)
        return;
    int visible = 0;
    for (const HitReadout& readout : hitReadouts)
    {
        if (readout.remaining <= 0)
            continue;
        // Keep damage numbers above health bars and attack/execute labels.
        Vec2 screen = CameraView::ToScreen(Project(readout.position, 142));
        screen.y -= (1.f - readout.remaining / .7f) * 32;
        if (screen.x < 20 || screen.x > 1240 || screen.y < 240 || screen.y > 670)
            continue;
        const float alpha = std::min(1.f, readout.remaining / .2f);
        const Color tint = readout.lethal ? Color(1, .69f, .27f, alpha) : Color(.94f, .96f, .9f, alpha);
        renderer.Text(screen.x - 12, screen.y, std::to_wstring(readout.damage), tint, .65f);
        ++visible;
    }
    PROFILE_COUNT("render.combat_readout_visible_count", visible);
    if (hitConfirmTime <= 0)
        return;
    const Color tint = hitConfirmLethal ? Color(1, .6f, .2f) : Color(.9f, .95f, .9f);
    for (int x : {-1, 1})
        for (int y : {-1, 1})
            renderer.Line(aim + Vec2(float(x * 9), float(y * 9)), aim + Vec2(float(x * 16), float(y * 16)), 2, tint);
    renderer.Text(aim.x + 20, aim.y + 16, hitConfirmLethal ? L"처치" : L"명중", tint, .6f);
}
