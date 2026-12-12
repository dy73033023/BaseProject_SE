#include "stdafx.h"
#include "LevelOneGame.h"
#include "Profiler.h"
#include "VillageEnvironment.h"
#include <algorithm>
#include <cmath>

LevelOneGame::PlayerProgress LevelOneGame::CaptureProgress() const
{
    return {level,      experience, totalExperience, points,   kills,  power, vitality,
            protection, magazine,   reserve,         grenades, health, armor, activities};
}

void LevelOneGame::ApplyProgress(const PlayerProgress& progress, bool arrival)
{
    PROFILE_SCOPE("world.apply_progress");
    level = progress.level;
    experience = progress.experience;
    totalExperience = progress.totalExperience;
    points = progress.points;
    kills = progress.kills;
    power = progress.power;
    vitality = progress.vitality;
    protection = progress.protection;
    magazine = progress.magazine;
    reserve = progress.reserve;
    grenades = progress.grenades;
    health = progress.health;
    armor = progress.armor;
    const bool explorationChanged = activities.recoveredRelays != progress.activities.recoveredRelays ||
                                    activities.recoveredCaches != progress.activities.recoveredCaches;
    activities = progress.activities;
    if (explorationChanged || arrival)
    {
        for (Outpost& outpost : outposts)
        {
            if (outpost.slot >= 0 && outpost.slot < int(activities.recoveredRelays.size()))
                outpost.secured = activities.recoveredRelays[outpost.slot];
        }
        items.RemoveIf(
            [this](const Item& item)
            {
                return item.cacheIndex >= 0 && item.cacheIndex < int(activities.recoveredCaches.size()) &&
                       activities.recoveredCaches[item.cacheIndex];
            });
    }
    completed = level == 5 && points == 0;
    if (!arrival)
        return;
    if (health <= 0)
    {
        health = MaximumHealth();
        armor = MaximumArmor();
        magazine = 24;
        reserve = std::max(72, reserve);
        grenades = std::max(1, grenades);
    }
    hitReadouts = {};
    hitConfirmTime = 0;
    CancelRelayDefense(false);
    dead = false;
    paused = statsOpen = journalOpen = shopOpen = mapOpen = craftOpen = travelRequested = false;
    reloadTime = shotCooldown = meleeCooldown = parryTime = parryCooldown = dodgeTime = dodgeCooldown = injury = 0;
    player = camera = transportPosition + Vec2(-144, 144);
    if (scene.Blocked(player, 18) || !navigation.Reachable(player))
        player = camera = transportPosition;
    navigation.UpdateTarget(player);
    damageDelay = 0;
    ClearInput();
    Notify(definition.safeVillage ? L"회색 보루 귀환 · 의뢰 담당자에게 E로 보고하고 보급을 정비하십시오."
                                  : L"전장 진입 · 티라니드 군체 접근! 수송 관문으로 돌아와 E를 누르면 귀환합니다.");
}

void LevelOneGame::UpdateResidents(float dt)
{
    PROFILE_SCOPE("village.background_update");
    if (!definition.safeVillage)
        return;
    residentTime += dt;
    if (residentTime >= .1f)
    {
        const float elapsed = std::min(.2f, residentTime);
        residentTime = 0;
        time += elapsed;
        UpdateNpcs(elapsed);
        if (definition.linkedVillages && !respawnTickets.empty())
            UpdateWildernessPopulation(elapsed);
    }
}

bool LevelOneGame::ConsumeTravelRequest()
{
    const bool requested = travelRequested;
    travelRequested = false;
    if (requested)
    {
        CancelRelayDefense(false);
        effects.clear();
    }
    return requested;
}

bool LevelOneGame::InteractTransport()
{
    const Vec2 delta = player - transportPosition;
    if (delta.x * delta.x + delta.y * delta.y > 180 * 180 || !scene.ClearLine(player, transportPosition))
        return false;
    PROFILE_SCOPE("world.transport_request");
    travelRequested = true;
    ClearInput();
    return true;
}

void LevelOneGame::BuildTransport()
{
    PROFILE_SCOPE("world.build_transport");
    transportPosition = definition.safeVillage ? definition.transportPosition : map.Spawn();
    Actor& pad = scene.Create("Transport.LandingPad", ActorLayer::GroundDetail, transportPosition, sceneryRoot.Id());
    pad.renderHalfSize = {300, 190};
    pad.draw = [this](const Actor& actor)
    {
        const Vec2 p = Project(actor.position);
        renderer.SoftEllipse(p, 175, 78, Color(.12f, .44f, .5f, .22f));
        for (int i = 0; i < 8; ++i)
        {
            const float a = i * 6.2831853f / 8;
            renderer.SoftEllipse(p + Vec2(std::cos(a) * 145, std::sin(a) * 60), 10, 7, Color(.3f, 1.4f, 1.5f, .6f));
        }
    };
    Actor& ship =
        scene.Create("Transport.TransferGate", ActorLayer::World, transportPosition + Vec2(0, -480), sceneryRoot.Id());
    const ResourceBounds bounds = renderer.MeshBounds("Transport_Gate");
    const Vec2 minimum = bounds.minimum * 48, maximum = bounds.maximum * 48;
    const float reach =
        std::max(std::abs(minimum.x), std::abs(maximum.x)) + std::max(std::abs(minimum.y), std::abs(maximum.y));
    ship.renderHalfSize = {reach * .8f + 40, reach * .4f + bounds.height * 48 + 40};
    if (definition.safeVillage)
    {
        Actor& footprint =
            scene.Create("Transport.HangarFootprint", ActorLayer::World, (minimum + maximum) * .5f, ship.Id());
        scene.SetCollider(footprint.Id(), (maximum - minimum) * .5f, true);
    }
    ship.draw = [this](const Actor& actor)
    {
        const Vec2 p = Project(actor.position);
        renderer.SoftEllipse(p + Vec2(12, 12), 165, 62, Color(0, 0, 0, .4f));
        renderer.Mesh("Transport_Gate", p);
        const Vec2 left = actor.position + Vec2(-76.8f, 144), right = actor.position + Vec2(76.8f, 144);
        renderer.MaterialQuad(Project(left, 168), Project(right, 168), Project(right, 12), Project(left, 12), {0, 0},
                              {1, 0}, {1, 1}, {0, 1}, 11, Color(.2f, 1.1f, 1.35f, .65f));
        const Vec2 delta = player - transportPosition;
        if (delta.x * delta.x + delta.y * delta.y < 600 * 600)
            renderer.Text(p.x - 105, p.y - 165,
                          definition.safeVillage ? L"E · 수송 관문 / 전장 출격" : L"E · 수송 관문 / 마을 귀환",
                          Color(.65f, .94f, 1), .8f);
    };
}

int LevelOneGame::RecordTown() const
{
    return definition.linkedVillages && !dead ? VillageLayout::Find(player) : -1;
}

bool LevelOneGame::CanRestoreTown(int town) const
{
    return definition.linkedVillages && town >= 0 && town < VillageLayout::Count &&
           navigation.Reachable(VillageLayout::Center(town)) && !scene.Blocked(VillageLayout::Center(town), 18);
}

bool LevelOneGame::RestoreTown(int town)
{
    if (!CanRestoreTown(town))
        return false;
    player = camera = checkpoint = VillageLayout::Center(town);
    navigation.UpdateTarget(player);
    ClearInput();
    return true;
}
