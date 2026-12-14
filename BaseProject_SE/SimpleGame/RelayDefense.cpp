#include "stdafx.h"
#include "LevelOneGame.h"
#include "Profiler.h"
#include <algorithm>
#include <cmath>

bool LevelOneGame::StartRelayDefense(Outpost& outpost, int slot)
{
    PROFILE_SCOPE("relay_defense.start");
    if (definition.safeVillage || dead || !outpost.secured || !outpost.IsActive() ||
        scene.Find(outpost.Id()) != &outpost || slot < 0 || slot >= int(activities.defendedRelays.size()) ||
        !activities.recoveredRelays[slot])
        return false;
    if (outpost.slot != slot)
        return false;
    const Vec2 delta = player - outpost.WorldPosition();
    if (delta.x * delta.x + delta.y * delta.y >= 110 * 110 || !scene.ClearLine(player, outpost.WorldPosition()))
        return false;
    if (activities.defendedRelays[slot])
    {
        Notify(L"이 거점의 방어 보상은 이미 받았습니다. 다른 거점이나 의뢰를 탐험하십시오.");
        return false;
    }
    if (relayDefense.Active())
    {
        Notify(L"통신 거점 방어가 진행 중입니다. 금색 추적 표시의 거점을 지키십시오.");
        return false;
    }
    relayDefense = {};
    relayDefense.anchor = outpost.Id();
    relayDefense.slot = slot;
    relayDefense.killsAtStart = kills;
    SpawnEnemies(6); // Reuses reachable, offscreen spawns and the existing 56-enemy cap.
    PROFILE_COUNT("relay_defense.started_count", 1);
    Notify(L"거점 방어 시작 · 범위 안 30초 유지 + 적 6마리 처치 · 제한 60초 / 이탈 8초 시 중단");
    return true;
}

void LevelOneGame::CancelRelayDefense(bool notify)
{
    if (!relayDefense.Active())
        return;
    relayDefense = {};
    PROFILE_COUNT("relay_defense.cancelled_count", 1);
    if (notify)
        Notify(L"거점 방어 중단 · 보상은 지급되지 않았습니다. 복구된 거점에서 E로 재시도할 수 있습니다.");
}

int LevelOneGame::RelayDefenseKills() const
{
    return relayDefense.Active()
               ? std::min(RelayDefenseRules::RequiredKills, std::max(0, kills - relayDefense.killsAtStart))
               : 0;
}

void LevelOneGame::UpdateRelayDefense(float dt)
{
    if (!relayDefense.Active())
        return;
    PROFILE_SCOPE("relay_defense.update");
    const Actor* anchor = scene.Find(relayDefense.anchor);
    const int slot = relayDefense.slot;
    if (dead || travelRequested || definition.safeVillage || !anchor || !anchor->IsActive() || slot < 0 ||
        slot >= int(activities.defendedRelays.size()) || !activities.recoveredRelays[slot] ||
        activities.defendedRelays[slot])
    {
        CancelRelayDefense(false);
        return;
    }
    if (!std::isfinite(dt) || dt <= 0)
        return;
    const float elapsed = std::min(.1f, dt);
    const Vec2 delta = player - anchor->WorldPosition();
    const bool inside =
        delta.x * delta.x + delta.y * delta.y <= RelayDefenseRules::Radius * RelayDefenseRules::Radius &&
        scene.ClearLine(player, anchor->WorldPosition());
    relayDefense.remainingSeconds = std::max(0.f, relayDefense.remainingSeconds - elapsed);
    if (inside)
    {
        relayDefense.heldSeconds = std::min(RelayDefenseRules::HoldSeconds, relayDefense.heldSeconds + elapsed);
        relayDefense.outsideSeconds = 0;
    }
    else
        relayDefense.outsideSeconds += elapsed;
    PROFILE_COUNT("relay_defense.held_seconds", relayDefense.heldSeconds);
    PROFILE_COUNT("relay_defense.remaining_seconds", relayDefense.remainingSeconds);
    PROFILE_COUNT("relay_defense.kill_count", RelayDefenseKills());
    if (relayDefense.outsideSeconds >= RelayDefenseRules::OutsideSeconds || relayDefense.remainingSeconds <= 0)
    {
        CancelRelayDefense(true);
        return;
    }
    if (relayDefense.heldSeconds >= RelayDefenseRules::HoldSeconds &&
        RelayDefenseKills() >= RelayDefenseRules::RequiredKills && activities.ClaimDefense(slot))
    {
        relayDefense = {}; // Mark the reward before any subsequent update/input can repeat it.
        GainExperience(RelayDefenseRules::Experience);
        PROFILE_COUNT("relay_defense.completed_count", 1);
        Notify(L"거점 방어 완료 · 경험치 75 / 보급 증서 50 / 회수 물자 2 · 귀환 후 F5로 기록 가능");
    }
}

void LevelOneGame::DrawRelayDefenseArea(const Actor& area)
{
    if (!relayDefense.Active() || area.Parent() != relayDefense.anchor)
        return;
    PROFILE_SCOPE("render.relay_defense_area");
    static const std::array<Vec2, 33> circle = []
    {
        std::array<Vec2, 33> points{};
        for (int index = 0; index <= 32; ++index)
        {
            const float angle = index * 6.2831853f / 32;
            points[index] = {std::cos(angle) * RelayDefenseRules::Radius, std::sin(angle) * RelayDefenseRules::Radius};
        }
        return points;
    }();
    const Color tint = relayDefense.outsideSeconds > 0 ? Color(1.25f, .32f, .12f, .8f) : Color(.25f, 1.1f, .95f, .7f);
    const float progress = relayDefense.heldSeconds / RelayDefenseRules::HoldSeconds;
    for (int index = 0; index < 32; ++index)
    {
        const Vec2 from = area.position + circle[index], to = area.position + circle[index + 1];
        renderer.Line(Project(from), Project(to), 2, tint);
        const float fill = std::min(1.f, progress * 32 - index);
        if (fill > 0)
            renderer.Line(Project(from), Project(from + (to - from) * fill), 3.5f, Color(1.2f, .85f, .3f, .9f));
    }
    const Vec2 center = Project(area.position, 4);
    renderer.SoftEllipse(center, 72, 32, Color(.1f, .9f, .8f, .18f));
}
