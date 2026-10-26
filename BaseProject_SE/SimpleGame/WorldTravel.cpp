#include "stdafx.h"
#include "LevelOneGame.h"
#include "Profiler.h"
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
    activities = progress.activities;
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
        effects.clear();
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
        scene.Create("Transport.TransferGate", ActorLayer::World, transportPosition + Vec2(0, -96), sceneryRoot.Id());
    ship.renderHalfSize = {300, 380};
    ship.draw = [this](const Actor& actor)
    {
        const Vec2 p = Project(actor.position);
        renderer.SoftEllipse(p + Vec2(12, 12), 165, 62, Color(0, 0, 0, .4f));
        renderer.Mesh("Transport_Gate", p);
        const Vec2 left = actor.position + Vec2(-76.8f, -57.6f), right = actor.position + Vec2(76.8f, -57.6f);
        renderer.MaterialQuad(Project(left, 168), Project(right, 168), Project(right, 12), Project(left, 12), {0, 0},
                              {1, 0}, {1, 1}, {0, 1}, 11, Color(.2f, 1.1f, 1.35f, .65f));
        const Vec2 delta = player - transportPosition;
        if (delta.x * delta.x + delta.y * delta.y < 600 * 600)
            renderer.Text(p.x - 105, p.y - 165,
                          definition.safeVillage ? L"E · 수송 관문 / 전장 출격" : L"E · 수송 관문 / 마을 귀환",
                          Color(.65f, .94f, 1), .8f);
    };
}
