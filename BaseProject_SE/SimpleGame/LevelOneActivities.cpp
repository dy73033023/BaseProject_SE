#include "stdafx.h"
#include "LevelOneGame.h"
#include "Profiler.h"
#include "VillageEnvironment.h"
#include <algorithm>
#include <cmath>

void LevelOneGame::BuildActivities()
{
    PROFILE_SCOPE("activities.build");
    std::vector<Vec2> placed;
    std::vector<Vec2> eligible;
    for (Vec2 point : map.Floors())
    {
        const Vec2 delta = point - map.Spawn();
        if (delta.x * delta.x + delta.y * delta.y >= 300 * 300 && navigation.Reachable(point) &&
            !scene.Blocked(point, 18))
            eligible.push_back(point);
    }
    // Greedy spreading uses reachable floors and leaves combat RNG untouched.
    for (int index = 0; index < 12; ++index)
    {
        float best = 0;
        Vec2 chosen;
        for (Vec2 point : eligible)
        {
            const auto distance = [](Vec2 a)
            {
                return a.x * a.x + a.y * a.y;
            };
            float score = distance(point - map.Spawn());
            for (Vec2 other : placed)
                score = std::min(score, distance(point - other));
            if (score > best)
            {
                best = score;
                chosen = point;
            }
        }
        if (best < 60 * 60)
            break;
        placed.push_back(chosen);
        Item& cache = items.push_back({chosen, ItemKind::Salvage});
        cache.cacheIndex = index;
    }
    PROFILE_COUNT("activities.salvage_cache_count", placed.size());
}

void LevelOneGame::DiscussContract(int index)
{
    PROFILE_SCOPE("quest.interact");
    auto& contract = activities.contracts[index];
    if (index == 0 && contract.claimed)
    {
        if (!activities.bountyAccepted)
        {
            activities.bountyAccepted = true;
            activities.bountyBaseline = kills;
            Notify(L"반복 토벌 수락 · 지금부터 12마리 처치 후 경비병에게 보고 · 증서 90 / 경험치 80");
        }
        else if (activities.BountyProgress(kills) == 12)
        {
            activities.bountyAccepted = false;
            ++activities.bountiesCompleted;
            activities.credits += 90;
            GainExperience(80);
            Notify(L"토벌 보고 완료 · 증서 90 / 경험치 80 · 다시 E로 다음 토벌 수락");
        }
        else
        {
            Notify(L"반복 토벌 · " + std::to_wstring(activities.BountyProgress(kills)) + L" / 12 · 경비병에게 보고");
        }
        return;
    }
    if (!contract.accepted)
    {
        activities.Accept(index, kills);
        trackedActivity = index;
        Notify(std::wstring(L"의뢰 수락 · ") + WorldActivities::Title(index) + L" · T 목표 전환 / Tab 작전 기록");
        return;
    }
    const int reward = activities.Claim(index, kills, activities.securedRelays, 3);
    if (reward > 0)
    {
        GainExperience(reward);
        Notify(activities.Finished() ? L"변경 작전 완료 · 보급과 통신이 돌아왔습니다. 자유 탐험을 계속할 수 있습니다."
                                     : std::wstring(L"의뢰 완료 · 경험치 ") + std::to_wstring(reward) +
                                           L" / 보급 증서 " + std::to_wstring(60 + index * 20) + L" 획득");
        PROFILE_COUNT("quest.reported_count", activities.ReportedCount());
        if (activities.Finished())
        {
            journalOpen = true;
            ClearInput();
            PROFILE_COUNT("quest.operation_completed_count", 1);
        }
    }
    else if (contract.claimed)
    {
        Notify(L"이미 보상을 받은 의뢰입니다. 다른 주민의 의뢰나 자유 탐사를 진행하십시오.");
    }
    else
    {
        Notify(std::wstring(WorldActivities::Title(index)) + L" · " +
               std::to_wstring(activities.Progress(index, kills, activities.securedRelays, 3)) + L" / " +
               std::to_wstring(activities.Required(index, 3)) + L" · 완료 후 담당 NPC에게 E 보고");
    }
}

void LevelOneGame::BuySupply(int choice)
{
    PROFILE_SCOPE("economy.purchase");
    if (choice < 1 || choice > 3)
        return;
    const Actor* seller = scene.Find(shopkeeper);
    if (!seller || !seller->IsActive())
    {
        shopOpen = false;
        return;
    }
    const Vec2 delta = seller->WorldPosition() - player;
    if (delta.x * delta.x + delta.y * delta.y > 110 * 110 || !scene.ClearLine(player, seller->WorldPosition()))
    {
        shopOpen = false;
        Notify(L"보급관에게 다시 접근하십시오.");
        return;
    }
    const int price = choice == 1 ? 25 : choice == 2 ? 20 : 35;
    if ((choice == 1 && health >= MaximumHealth()) || (choice == 2 && reserve >= 240) || (choice == 3 && grenades >= 5))
    {
        Notify(L"이미 가득 차 있습니다. 보급 증서는 사용하지 않았습니다.");
        return;
    }
    if (activities.credits < price)
    {
        Notify(L"보급 증서가 부족합니다. NPC 의뢰를 완료하거나 폐허 물자를 수집하십시오.");
        return;
    }
    activities.credits -= price;
    if (choice == 1)
        health = std::min(MaximumHealth(), health + 45);
    else if (choice == 2)
        reserve = std::min(240, reserve + 48);
    else
        ++grenades;
    Notify(L"보급품 구매 완료 · 남은 증서 " + std::to_wstring(activities.credits));
}

void LevelOneGame::DrawActivityPanel()
{
    PROFILE_SCOPE("render.activity_panel");
    const Color gold(.93f, .71f, .35f), white(.85f, .88f, .83f), muted(.51f, .62f, .60f);
    renderer.Rect(0, 0, 1280, 800, Color(0, 0, 0, .72f));
    renderer.Rect(140, 105, 1000, 555, Color(.035f, .055f, .06f, .98f));
    renderer.Rect(140, 105, 1000, 3, gold);
    renderer.Text(170, 125,
                  craftOpen  ? L"야전 제작 · 마을 정비"
                  : shopOpen ? L"보급 교환소"
                             : L"탐사 수첩 · 카다쿠 변경",
                  gold, 1.2f);
    renderer.Text(170, 172,
                  L"보급 증서 " + std::to_wstring(activities.credits) + L"   회수 물자 " +
                      std::to_wstring(activities.salvage) + L"   성장 레벨 " + std::to_wstring(level) +
                      L"   거점 방어 " + std::to_wstring(activities.DefenseCount()) + L" / 3",
                  white, .85f);
    if (craftOpen)
    {
        renderer.Text(170, 240, L"1 · 탄약 제작 : 물자 2 → 예비 탄약 최대 48", white, .9f);
        renderer.Text(170, 300, L"2 · 수류탄 제작 : 물자 3 → 수류탄 1개", white, .9f);
        renderer.Text(170, 360, L"3 · 방어구 수리 : 물자 1 → 방어구 최대 50", white, .9f);
        renderer.Text(170, 420, L"4 · 안전 마을 휴식 : 증서 15 → 체력·방어구 완전 회복", white, .85f);
        renderer.Text(170, 480, L"마을에서만 정비 가능 · 정찰병 의뢰에도 물자 5개가 필요합니다.", muted, .75f);
        renderer.Text(170, 530,
                      toastTime > 0 ? toast
                                    : L"적에게서 회수한 물자로 제작합니다. 가득 찬 품목은 재료를 쓰지 않습니다.",
                      gold, .7f);
    }
    else if (shopOpen)
    {
        renderer.Text(170, 240, L"1 · 응급 처치 / 체력 최대 45 회복                증서 25", white, .9f);
        renderer.Text(170, 300, L"2 · 예비 탄약 최대 48 보충                       증서 20", white, .9f);
        renderer.Text(170, 360, L"3 · 수류탄 1개                                    증서 35", white, .9f);
        renderer.Text(170, 430, L"의뢰 보상과 폐허 수색으로 보급 증서를 얻을 수 있습니다.", muted, .8f);
        renderer.Text(170, 480, toastTime > 0 ? toast : L"숫자 키로 구매 · 보유량이 가득 차면 결제하지 않습니다.", gold,
                      .72f);
    }
    else
    {
        const wchar_t* objectives[] = {L"수락 이후 티라니드 8마리 처치 · 경비병에게 보고",
                                       L"보라색 상자의 회수 물자 5개 전달 · 정찰병에게 보고",
                                       L"금색 통신 거점 모두 복구 · 기술병에게 보고"};
        for (int index = 0; index < 3; ++index)
        {
            const auto& contract = activities.contracts[index];
            const wchar_t* status = contract.claimed                                              ? L"완료"
                                    : !contract.accepted                                          ? L"미수락"
                                    : activities.Ready(index, kills, activities.securedRelays, 3) ? L"보고 가능"
                                                                                                  : L"진행 중";
            const float y = 225.f + index * 94;
            renderer.Text(170, y,
                          std::wstring(WorldActivities::Title(index)) + L" · " + status + L" · " +
                              WorldActivities::Contact(index),
                          gold, .9f);
            renderer.Text(170, y + 32, objectives[index], white, .78f);
            renderer.Text(170, y + 58,
                          contract.claimed ? WorldActivities::Outcome(index) : WorldActivities::Purpose(index),
                          contract.claimed ? Color(.45f, .8f, .68f) : muted, .63f);
            renderer.Text(940, y,
                          std::to_wstring(
                              contract.accepted ? activities.Progress(index, kills, activities.securedRelays, 3) : 0) +
                              L" / " + std::to_wstring(activities.Required(index, 3)),
                          white, .85f);
        }
        renderer.Text(
            170, 518,
            L"반복 토벌 · " + std::to_wstring(activities.BountyProgress(kills)) + L" / 12 · 완료 " +
                std::to_wstring(activities.bountiesCompleted) +
                (activities.bountyAccepted ? L"회 · 경비병에게 보고" : L"회 · 첫 토벌 완료 후 경비병에게 수락"),
            muted, .72f);
        renderer.Rect(160, 552, 960, 46, Color(.06f, .10f, .10f));
        renderer.Text(170, 559,
                      L"보고 " + std::to_wstring(activities.ReportedCount()) + L" / 3 · " +
                          activities.OperationSummary(),
                      gold, .67f);
        renderer.Text(170, 580,
                      activities.Finished()
                          ? L"수첩을 닫고 자유 탐험 계속 · T 마을 탐험 / 경비병 E 반복 토벌 / F5 기록"
                          : L"목표 달성 후 담당 주민에게 E 보고 · T 추적 전환 · M 지도 · F5 거점 기록",
                      muted, .6f);
    }
    renderer.Text(170, 610, craftOpen ? L"B / Esc · 닫기" : L"Tab / J / Esc · 닫기", gold, .85f);
}

void LevelOneGame::CraftSupply(int choice)
{
    PROFILE_SCOPE("economy.craft_supply");
    if (choice < 1 || choice > 4 || !definition.linkedVillages || VillageLayout::Find(player) < 0)
        return;
    if ((choice == 1 && reserve >= 240) || (choice == 2 && grenades >= 5) || (choice == 3 && armor >= MaximumArmor()) ||
        (choice == 4 && health >= MaximumHealth() && armor >= MaximumArmor()))
    {
        Notify(L"이미 가득 차 있습니다. 재료와 증서를 사용하지 않았습니다.");
        return;
    }
    const int cost = choice == 1 ? 2 : choice == 2 ? 3 : 1;
    if (choice == 4 ? activities.credits < 15 : activities.salvage < cost)
    {
        Notify(L"재료 또는 보급 증서가 부족합니다.");
        return;
    }
    if (choice == 4)
    {
        activities.credits -= 15;
        health = MaximumHealth();
        armor = MaximumArmor();
    }
    else
    {
        activities.salvage -= cost;
        if (choice == 1)
            reserve = std::min(240, reserve + 48);
        else if (choice == 2)
            ++grenades;
        else
            armor = std::min(MaximumArmor(), armor + 50);
    }
    PROFILE_COUNT("economy.craft_success_count", 1);
    Notify(choice == 4 ? L"휴식 완료 · 체력과 방어구 회복" : L"정비 완료 · 소지품에 즉시 반영되었습니다.");
}

void LevelOneGame::TravelToTown(int town)
{
    PROFILE_SCOPE("exploration.fast_travel");
    if (!definition.linkedVillages || VillageLayout::Find(player) < 0)
    {
        Notify(L"빠른 이동은 안전한 마을 안에서만 사용할 수 있습니다.");
        return;
    }
    if (town < 0 || town >= VillageLayout::Count || !activities.discovered[town])
    {
        Notify(L"먼저 직접 방문하여 수송 경로를 개방하십시오.");
        return;
    }
    const Vec2 destination = VillageLayout::Center(town);
    if (scene.Blocked(destination, 18) || !navigation.Reachable(destination))
    {
        Notify(L"도착 지점이 막혀 있습니다. 이동을 취소했습니다.");
        return;
    }
    player = camera = checkpoint = destination;
    navigation.UpdateTarget(player);
    mapOpen = false;
    dodgeTime = parryTime = 0;
    effects.clear();
    ClearInput();
    PROFILE_COUNT("exploration.fast_travel_count", 1);
    Notify(std::wstring(VillageLayout::Name(town)) + L" 도착 · M 지도 / B 정비 / E 주민 대화");
}

void LevelOneGame::DrawTravelPanel()
{
    PROFILE_SCOPE("render.travel_panel");
    const Color gold(.93f, .71f, .35f), white(.85f, .88f, .83f), muted(.51f, .62f, .60f);
    renderer.Rect(0, 0, 1280, 800, Color(0, 0, 0, .75f));
    renderer.Rect(110, 95, 1060, 610, Color(.035f, .055f, .06f, .98f));
    renderer.Rect(110, 95, 1060, 3, gold);
    renderer.Text(140, 120, localMapOpen ? L"주변 상세 지도 · 주민과 시설" : L"변경 수송망 · 탐험과 마을 발견", gold,
                  1.1f);
    if (localMapOpen)
    {
        DrawLocalMapPanel();
        renderer.Text(140, 630, L"V: 전체 수송망 / 주변 상세 전환 · 1~5: 기존 빠른 이동 · M / Esc: 닫기", gold, .7f);
        renderer.Text(140, 670, L"표시는 관측된 실제 위치입니다. 시설에 접근해 E로 대화·보급·치료를 이용하십시오.",
                      muted, .7f);
        return;
    }
    const auto point = [](Vec2 p)
    {
        return Vec2(180 + p.x / 40, 190 + p.y / 40);
    };
    for (int end : {0, 2, 3, 4})
        renderer.Line(point(VillageLayout::Center(1)), point(VillageLayout::Center(end)), 4, muted);
    for (int town = 0; town < VillageLayout::Count; ++town)
    {
        const Vec2 p = point(VillageLayout::Center(town));
        const bool known = activities.discovered[town];
        const Color color = known ? VillageLayout::Tone(town) : muted;
        renderer.Rect(p.x - 9, p.y - 9, 18, 18, color);
        renderer.Text(p.x - 4, p.y - 7, std::to_wstring(town + 1), Color(0, 0, 0), .6f);
        renderer.Text(680, 220 + town * 65.f,
                      std::to_wstring(town + 1) + L" · " + VillageLayout::Name(town) +
                          (known ? L" · 개방" : L" · 미방문"),
                      color, .83f);
        renderer.Text(680, 248 + town * 65.f, VillageLayout::Theme(town), muted, .7f);
    }
    if (definition.linkedVillages)
    {
        const Vec2 p = point(player);
        renderer.Rect(p.x - 3, p.y - 3, 6, 6, gold);
        renderer.Text(140, 590, L"금색 점: 현재 위치 · 연결 도로: 사냥터 · 첫 방문: 경험치 40 / 증서 20", white, .75f);
    }
    else
        renderer.Text(140, 590, L"현재 공세 전장에 있습니다. 수송 관문에서 E로 마을에 귀환하십시오.", white, .75f);
    renderer.Text(140, 630, L"안전 마을에서 1~5: 빠른 이동 · V: 주변 상세 · M / Esc: 닫기", gold, .7f);
    renderer.Text(140, 670,
                  toastTime > 0 ? toast : L"직접 탐험하여 경로 개방 · F5 거점 기록 / F9 복원은 안전 마을에서 사용",
                  muted, .7f);
}
