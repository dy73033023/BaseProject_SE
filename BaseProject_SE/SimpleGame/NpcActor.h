#pragma once
#include "Actor.h"
#include <array>

enum class NpcRole
{
    Guard,
    Scout,
    Medic,
    Quartermaster,
    Engineer,
    Resident
};

// SceneGraph owns NPC lifetime; LevelOneGame schedules bounded, local civilian behaviour.
class NpcActor : public Actor
{
  public:
    NpcActor(Vec2 position, NpcRole role)
        : Actor(position), role(role), home(position), target(position), visualPosition(position)
    {
        renderHalfSize = {130, 160};
    }

    NpcRole role;
    std::wstring displayName;
    std::wstring workplace;
    std::string homeTown, state = "idle";
    Vec2 home, target, facing = {1, 0};
    Vec2 visualPosition;
    std::array<Vec2, 4> route;
    int routeCount = 0, routeIndex = 0;
    float health = 100, decisionTime = 0, serviceCooldown = 0, conversationTime = 0;
    float movementTime = 0;
    bool moving = false, nearby = false, threatened = false;

    const char* RoleId() const
    {
        switch (role)
        {
        case NpcRole::Guard:
            return "guard";
        case NpcRole::Scout:
            return "scout";
        case NpcRole::Medic:
            return "medic";
        case NpcRole::Quartermaster:
            return "quartermaster";
        case NpcRole::Engineer:
            return "engineer";
        default:
            return "resident";
        }
    }

    const wchar_t* RoleName() const
    {
        switch (role)
        {
        case NpcRole::Guard:
            return L"경비병";
        case NpcRole::Scout:
            return L"정찰병";
        case NpcRole::Medic:
            return L"의무병";
        case NpcRole::Quartermaster:
            return L"보급관";
        case NpcRole::Engineer:
            return L"기술병";
        default:
            return L"피난민";
        }
    }

    Color Tint() const
    {
        switch (role)
        {
        case NpcRole::Guard:
            return {.65f, .85f, 1.f};
        case NpcRole::Scout:
            return {.6f, 1.f, .7f};
        case NpcRole::Medic:
            return {1.f, .85f, .8f};
        case NpcRole::Quartermaster:
            return {1.f, .85f, .5f};
        case NpcRole::Engineer:
            return {1.f, .6f, .4f};
        default:
            return {.7f, .72f, .8f};
        }
    }
};
