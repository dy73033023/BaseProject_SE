#include "stdafx.h"
#include "LevelOneGame.h"
#include "Profiler.h"
#include <algorithm>
#include <cmath>

namespace
{
    float NpcDistance(Vec2 delta)
    {
        return std::sqrt(delta.x * delta.x + delta.y * delta.y);
    }
} // namespace

void LevelOneGame::BuildNpcs()
{
    PROFILE_SCOPE("npc.build_population");
    npcs.clear();
    npcRegions.clear();
    std::vector<Vec2> centers{map.Spawn()};
    for (const Outpost& outpost : outposts)
    {
        centers.push_back(outpost.position);
    }
    const NpcRole roles[] = {NpcRole::Guard,         NpcRole::Guard,    NpcRole::Scout,    NpcRole::Medic,
                             NpcRole::Quartermaster, NpcRole::Engineer, NpcRole::Resident, NpcRole::Resident};
    const wchar_t* names[] = {L"카엘", L"바렌", L"레나", L"미라", L"오렌", L"세라", L"엘린", L"다린"};
    for (size_t site = 0; site < centers.size(); ++site)
    {
        const Vec2 center = centers[site];
        const std::string id = "npc_camp_" + std::to_string(site);
        const std::wstring name = site == 0 ? L"전방 집결지" : L"통신 거점 " + std::to_wstring(site);
        npcRegions.push_back({id, name, center - Vec2(450, 450), center + Vec2(450, 450)});
        std::vector<Vec2> candidates;
        for (Vec2 position : map.Floors())
        {
            const float distance = NpcDistance(position - center);
            if (distance < 350 && distance > 70 && navigation.Reachable(position) && !scene.Blocked(position, 18))
            {
                candidates.push_back(position);
            }
        }
        std::stable_sort(candidates.begin(), candidates.end(),
                         [center](Vec2 a, Vec2 b)
                         {
                             return NpcDistance(a - center) < NpcDistance(b - center);
                         });
        int member = 0;
        for (Vec2 position : candidates)
        {
            bool occupied = false;
            for (const NpcActor& other : npcs)
            {
                occupied = occupied || NpcDistance(position - other.home) < 65;
            }
            if (occupied)
            {
                continue;
            }
            NpcActor npc(position, roles[member]);
            npc.displayName = std::wstring(names[member]) + L" " + std::to_wstring(site + 1);
            npc.homeTown = id;
            npc.nearby = NpcDistance(position - player) < 1200;
            npc.state = npc.nearby ? "idle" : "dormant";
            npc.decisionTime = float(member) * .07f;
            npc.route[0] = position;
            npc.routeCount = 1;
            for (Vec2 point : candidates)
            {
                const float distance = NpcDistance(point - position);
                if (distance > 65 && distance < 210 && scene.ClearLine(position, point))
                {
                    npc.route[npc.routeCount++] = point;
                    if (npc.routeCount == int(npc.route.size()))
                    {
                        break;
                    }
                }
            }
            npcs.push_back(npc);
            if (++member == 8)
            {
                break;
            }
        }
    }
    PROFILE_COUNT("npc.population_count", npcs.size());
}

void LevelOneGame::UpdateNpcs(float dt)
{
    PROFILE_SCOPE("npc.update");
    for (NpcActor& npc : npcs)
    {
        npc.serviceCooldown = std::max(0.f, npc.serviceCooldown - dt);
        npc.conversationTime = std::max(0.f, npc.conversationTime - dt);
        npc.decisionTime -= dt;
        if (npc.decisionTime <= 0)
        {
            PROFILE_COUNT("npc.decision_count", 1);
            npc.nearby = NpcDistance(npc.position - player) < 1200;
            npc.decisionTime = npc.nearby ? .5f : 2.f;
            npc.threatened = false;
            if (!npc.nearby)
            {
                npc.state = "dormant";
                npc.moving = false;
                npc.movementTime = 0;
                npc.visualPosition = npc.position;
                continue;
            }
            for (const Enemy& enemy : enemies)
            {
                PROFILE_COUNT("npc.threat_candidate_count", 1);
                if (enemy.health > 0 && NpcDistance(enemy.position - npc.position) < 280 &&
                    scene.ClearLine(npc.position, enemy.position))
                {
                    npc.threatened = true;
                    break;
                }
            }
            if (npc.threatened)
            {
                npc.state = npc.role == NpcRole::Guard ? "alert" : "sheltering";
                npc.target = npc.role == NpcRole::Guard ? npc.position : npc.home;
            }
            else if (npc.conversationTime > 0)
            {
                npc.state = "talking";
                npc.target = npc.position;
            }
            else if (npc.role == NpcRole::Guard || npc.role == NpcRole::Scout || npc.role == NpcRole::Resident)
            {
                npc.state = "patrolling";
                if (NpcDistance(npc.target - npc.position) < 10)
                {
                    npc.routeIndex = (npc.routeIndex + 1) % npc.routeCount;
                    npc.target = npc.route[npc.routeIndex];
                    if (!scene.ClearLine(npc.position, npc.target))
                    {
                        npc.target = npc.home;
                    }
                }
            }
            else
            {
                npc.state = npc.serviceCooldown > 0 ? "resting" : "working";
                npc.target = npc.home;
            }
        }
        if (!npc.nearby)
        {
            PROFILE_COUNT("npc.dormant_count", 1);
            continue;
        }
        PROFILE_COUNT("npc.active_count", 1);
        // Collision movement runs at 10 Hz; rendering interpolates each simulation step.
        npc.visualPosition = npc.visualPosition + (npc.position - npc.visualPosition) * std::min(1.f, dt * 16);
        npc.movementTime += dt;
        if (npc.movementTime < .1f)
        {
            continue;
        }
        const float movementDt = std::min(.15f, npc.movementTime);
        npc.movementTime = 0;
        npc.moving = false;
        PROFILE_COUNT("npc.movement_tick_count", 1);
        const Vec2 delta = npc.target - npc.position;
        const float distance = NpcDistance(delta);
        if (distance > 8 && npc.conversationTime <= 0)
        {
            npc.facing = delta * (1.f / distance);
            const Vec2 before = npc.position;
            Move(npc.position,
                 npc.facing * std::min(distance, movementDt * (npc.role == NpcRole::Scout ? 75.f : 48.f)));
            npc.moving = NpcDistance(npc.position - before) > .01f;
            if (!npc.moving)
            {
                npc.target = npc.home;
                npc.state = "waiting";
            }
        }
    }
}

void LevelOneGame::DrawNpc(const NpcActor& npc)
{
    PROFILE_SCOPE("render.npc");
    const Vec2 screen = Project(npc.visualPosition);
    renderer.SoftEllipse(screen, 26, 11, Color(0, 0, 0, .5f));
    const Vec2 direction((npc.facing.x - npc.facing.y) * .8f, (npc.facing.x + npc.facing.y) * .4f);
    const int row = direction.y >= 0 ? (direction.x >= 0 ? 0 : 1) : (direction.x < 0 ? 2 : 3);
    const int frame = npc.moving ? int(time * 7 + float(npc.Id() % 4)) % 4 : 0;
    if (marineAtlas)
    {
        renderer.Sprite(marineAtlas, screen + Vec2(-48, -94), {96, 96}, frame, row, 4, 4, npc.Tint());
    }
    else
    {
        renderer.Model(models.Get(ModelCache::Marine), screen, direction.x >= 0 ? 1.f : -1.f, npc.moving ? 1.f : .08f,
                       npc.Tint(), .68f);
    }
    if (NpcDistance(npc.position - player) < 180)
    {
        renderer.Text(screen.x - 58, screen.y - 126, npc.displayName + L" · " + npc.RoleName(), npc.Tint(), .55f);
        const bool contact = npc.role == NpcRole::Guard || npc.role == NpcRole::Scout || npc.role == NpcRole::Engineer;
        renderer.Text(screen.x - 34, screen.y - 106,
                      npc.threatened ? L"주변 위험" : contact ? L"E 의뢰 / 보고" : npc.role == NpcRole::Quartermaster ? L"E 상점" : L"E 대화",
                      npc.Tint(), .55f);
    }
}

bool LevelOneGame::InteractNpc()
{
    PROFILE_SCOPE("npc.interact");
    NpcActor* nearest = nullptr;
    float distance = 100;
    for (NpcActor& npc : npcs)
    {
        const float current = NpcDistance(npc.position - player);
        if (current < distance && scene.ClearLine(player, npc.position))
        {
            nearest = &npc;
            distance = current;
        }
    }
    if (!nearest)
    {
        return false;
    }
    NpcActor& npc = *nearest;
    const std::wstring speaker = npc.displayName + L" · " + npc.RoleName() + L": ";
    for (const Enemy& enemy : enemies)
    {
        if (enemy.health > 0 && NpcDistance(enemy.position - npc.position) < 280 &&
            scene.ClearLine(npc.position, enemy.position))
        {
            Notify(speaker + L"적이 가까이 있습니다. 주변을 먼저 확보해 주십시오.");
            return true;
        }
    }
    npc.conversationTime = 3;
    npc.decisionTime = 0;
    if (npc.role == NpcRole::Guard || npc.role == NpcRole::Scout || npc.role == NpcRole::Engineer)
    {
        DiscussContract(npc.role == NpcRole::Guard ? 0 : npc.role == NpcRole::Scout ? 1 : 2);
        return true;
    }
    if (npc.role == NpcRole::Quartermaster)
    {
        shopOpen = true;
        shopkeeper = npc.Id();
        ClearInput();
        Notify(L"보급 증서를 교환합니다. 1 의료 / 2 탄약 / 3 수류탄 · Esc 닫기");
        return true;
    }
    if (npc.serviceCooldown > 0 && npc.role == NpcRole::Medic)
    {
        Notify(speaker + std::to_wstring(int(std::ceil(npc.serviceCooldown))) + L"초 후 다시 지원하겠습니다.");
    }
    else if (npc.role == NpcRole::Medic && health < MaximumHealth())
    {
        health = std::min(MaximumHealth(), health + 35);
        npc.serviceCooldown = 30;
        Notify(speaker + L"응급 처치 완료. 체력을 최대 35 회복했습니다.");
    }
    else
    {
        switch (npc.role)
        {
        case NpcRole::Guard:
            Notify(speaker + L"거점의 경계를 맡고 있습니다. 위험 신호를 주시하십시오.");
            break;
        case NpcRole::Scout:
            Notify(speaker + L"금색 지도 표식을 따라가면 통신 거점을 찾을 수 있습니다.");
            break;
        case NpcRole::Engineer:
            Notify(speaker + L"통신 거점 주변을 정리하고 E로 중계기를 복구해 주십시오.");
            break;
        case NpcRole::Resident:
            Notify(speaker + L"통신망이 돌아오면 구조대에 우리 위치를 알릴 수 있습니다.");
            break;
        default:
            Notify(speaker + L"현재 보급 상태는 충분합니다. 필요할 때 다시 찾아오십시오.");
            break;
        }
    }
    return true;
}
