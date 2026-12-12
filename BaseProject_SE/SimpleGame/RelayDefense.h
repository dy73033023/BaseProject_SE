#pragma once
#include "Actor.h"

namespace RelayDefenseRules
{
    const float Radius = 420.f;
    const float HoldSeconds = 30.f;
    const float LimitSeconds = 60.f;
    const float OutsideSeconds = 8.f;
    const int RequiredKills = 6;
    const int Experience = 75;
} // namespace RelayDefenseRules

// Temporary encounter state. Only WorldActivities::defendedRelays is persisted.
struct RelayDefenseState
{
    ActorId anchor = 0;
    int slot = -1, killsAtStart = 0;
    float heldSeconds = 0, remainingSeconds = RelayDefenseRules::LimitSeconds, outsideSeconds = 0;

    bool Active() const
    {
        return anchor != 0;
    }
};
