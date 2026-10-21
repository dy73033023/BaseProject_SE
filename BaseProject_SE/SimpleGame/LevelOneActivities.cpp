#include "stdafx.h"
#include "LevelOneGame.h"
#include "Profiler.h"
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
                return std::sqrt(a.x * a.x + a.y * a.y);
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
        if (best < 60)
            break;
        placed.push_back(chosen);
        items.push_back({chosen, ItemKind::Salvage});
    }
    PROFILE_COUNT("activities.salvage_cache_count", placed.size());
}

void LevelOneGame::DiscussContract(int index)
{
    PROFILE_SCOPE("quest.interact");
    auto& contract = activities.contracts[index];
    if (!contract.accepted)
    {
        activities.Accept(index, kills);
        Notify(std::wstring(L"의뢰 수락 · ") + WorldActivities::Title(index) + L" · Tab 수첩에서 목표 확인");
        return;
    }
    const int reward = activities.Claim(index, kills, activities.securedRelays, 3);
    if (reward > 0)
    {
        GainExperience(reward);
        Notify(activities.Finished() ? L"변경 작전 완료 · 보급과 통신이 돌아왔습니다. 자유 탐험을 계속할 수 있습니다."
                                     : std::wstring(L"의뢰 완료 · 경험치 ") + std::to_wstring(reward) +
                                           L" / 보급 증서 " + std::to_wstring(60 + index * 20) + L" 획득");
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
    renderer.Text(170, 125, shopOpen ? L"보급 교환소" : L"탐사 수첩 · 카다쿠 변경", gold, 1.2f);
    renderer.Text(170, 172,
                  L"보급 증서 " + std::to_wstring(activities.credits) + L"   회수 물자 " +
                      std::to_wstring(activities.salvage) + L"   성장 레벨 " + std::to_wstring(level),
                  white, .85f);
    if (shopOpen)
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
            renderer.Text(940, y,
                          std::to_wstring(
                              contract.accepted ? activities.Progress(index, kills, activities.securedRelays, 3) : 0) +
                              L" / " + std::to_wstring(activities.Required(index, 3)),
                          white, .85f);
        }
        renderer.Text(170, 518,
                      activities.Finished()
                          ? L"이번 지역의 지원 작전 완료 · 탐험은 계속할 수 있습니다."
                          : L"세 의뢰는 원하는 순서로 진행할 수 있습니다. 담당 NPC에게 E로 수락·보고합니다.",
                      muted, .72f);
        renderer.Text(170, 553, L"WASD 이동 · 마우스 사격 · E 상호작용 · I 능력치 · 진행은 현재 실행 동안 유지", muted,
                      .7f);
    }
    renderer.Text(170, 610, L"Tab / J / Esc · 닫기", gold, .85f);
}
