#include "stdafx.h"
#include "LevelOneGame.h"
#include "Profiler.h"
#include "VillageEnvironment.h"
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
    if (!definition.safeVillage)
        return;

    struct Station
    {
        NpcRole role;
        Vec2 position;
        const wchar_t* workplace;
        int count;
    };

    int serial = 0;
    for (int town = 0; town < VillageLayout::Count; ++town)
    {
        const Station stations[] = {
            {NpcRole::Guard, VillageLayout::Command(town), L"지휘소 경계", 2},
            {NpcRole::Guard, VillageLayout::Landing(town) + Vec2(-192, 384), L"출격장 경계", 2},
            {NpcRole::Scout, VillageLayout::Scout(town), L"정찰 대기소", 2},
            {NpcRole::Medic, VillageLayout::Medical(town), L"의무소", 2},
            {NpcRole::Quartermaster, VillageLayout::Supplies(town), L"보급창고", 2},
            {NpcRole::Engineer, VillageLayout::Workshop(town), L"정비소", 2},
            {NpcRole::Resident, VillageLayout::Residences(town), L"거주 구역", 4},
            {NpcRole::Resident, VillageLayout::Residences(town) + Vec2(768, 192), L"거주 구역", 4}};
        const wchar_t* names[] = {L"카엘", L"레나", L"미라", L"오렌", L"세라", L"엘린"};
        for (const Station& station : stations)
        {
            for (int member = 0; member < station.count; ++member)
            {
                const Vec2 desired = station.position + Vec2(120 + (member % 3) * 96.f, 144 + (member / 3) * 96.f);
                Vec2 position;
                float best = 240 * 240;
                bool found = false;
                for (Vec2 point : map.Floors())
                {
                    const Vec2 delta = point - desired;
                    const float score = delta.x * delta.x + delta.y * delta.y;
                    if (score >= best || !navigation.Reachable(point) || scene.Blocked(point, 18))
                        continue;
                    bool occupied = false;
                    for (const NpcActor& other : npcs)
                        occupied = occupied || NpcDistance(point - other.home) < 65;
                    if (!occupied)
                    {
                        best = score;
                        position = point;
                        found = true;
                    }
                }
                if (!found)
                    continue;
                NpcActor npc(position, station.role);
                npc.displayName = std::wstring(names[int(station.role)]) + L" " + std::to_wstring(++serial);
                npc.workplace = std::wstring(VillageLayout::Name(town)) + L" · " + station.workplace;
                npc.homeTown = VillageLayout::Id(town);
                npc.nearby = NpcDistance(position - player) < 1600;
                npc.state = npc.nearby ? "idle" : "dormant";
                npc.decisionTime = float(serial % 8) * .07f;
                npc.route[0] = position;
                npc.routeCount = 1;
                // Role-specific routines remain inside the workplace instead of crossing the village.
                for (Vec2 offset : {Vec2(96, 0), Vec2(96, 96), Vec2(0, 96)})
                {
                    const Vec2 point = position + offset;
                    if (navigation.Reachable(point) && !scene.Blocked(point, 18) && scene.ClearLine(position, point))
                        npc.route[npc.routeCount++] = point;
                }
                npcs.push_back(npc);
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
            npc.nearby = NpcDistance(npc.position - player) < 1600;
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
    const char* roles[] = {"NPC_Guard", "NPC_Scout", "NPC_Medic", "NPC_Quartermaster", "NPC_Technician", "NPC_Refugee"};
    ResourcePose pose;
    pose.yaw = std::atan2(npc.facing.x, npc.facing.y);
    pose.clip = "H_Walk";
    pose.seconds = time + float(npc.Id() % 17) * .13f;
    const float delta = std::min(1.f, NpcDistance(npc.target - npc.visualPosition) / 24.f);
    pose.movement = npc.moving ? delta : 0;
    renderer.Mesh(roles[static_cast<int>(npc.role)], screen, pose);
    if (NpcDistance(npc.position - player) < 180)
    {
        renderer.Text(screen.x - 58, screen.y - 126, npc.displayName + L" · " + npc.RoleName(), npc.Tint(), .55f);
        const bool contact = npc.role == NpcRole::Guard || npc.role == NpcRole::Scout || npc.role == NpcRole::Engineer;
        renderer.Text(screen.x - 34, screen.y - 106,
                      npc.threatened                       ? L"주변 위험"
                      : contact                            ? L"E 의뢰 / 보고"
                      : npc.role == NpcRole::Medic         ? (npc.serviceCooldown > 0 ? L"치료 준비 중" : L"E 치료")
                      : npc.role == NpcRole::Quartermaster ? L"E 상점"
                                                           : L"E 대화",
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
