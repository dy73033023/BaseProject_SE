#pragma once
#include <algorithm>
#include <array>
#include <string>

// Per-expedition contracts, with inventory retained for the current game session.
struct WorldActivities
{
    struct Contract
    {
        bool accepted = false, claimed = false;
        int baselineKills = 0;
    };

    std::array<Contract, 3> contracts;
    int credits = 0, salvage = 0, securedRelays = 0;
    std::array<bool, 5> discovered = {};
    std::array<bool, 3> recoveredRelays = {};
    std::array<bool, 12> recoveredCaches = {};
    bool bountyAccepted = false;
    int bountyBaseline = 0, bountiesCompleted = 0;

    bool Discover(int town)
    {
        if (town < 0 || town >= int(discovered.size()) || discovered[town])
            return false;
        discovered[town] = true;
        credits += 20;
        return true;
    }

    int BountyProgress(int kills) const
    {
        return bountyAccepted ? std::min(12, std::max(0, kills - bountyBaseline)) : 0;
    }

    static const wchar_t* Title(int index)
    {
        const wchar_t* titles[] = {L"외곽의 위협", L"폐허 속 보급선", L"돌아오는 응답"};
        return titles[index];
    }

    static const wchar_t* Contact(int index)
    {
        const wchar_t* contacts[] = {L"경비병", L"정찰병", L"기술병"};
        return contacts[index];
    }

    int Required(int index, int relays) const
    {
        return index == 0 ? 8 : index == 1 ? 5 : std::max(1, relays);
    }

    int Progress(int index, int kills, int secured, int relays) const
    {
        if (contracts[index].claimed)
            return Required(index, relays);
        const int count = index == 0   ? std::max(0, kills - contracts[index].baselineKills)
                          : index == 1 ? salvage
                                       : secured;
        return std::min(count, Required(index, relays));
    }

    bool Ready(int index, int kills, int secured, int relays) const
    {
        return contracts[index].accepted && !contracts[index].claimed &&
               Progress(index, kills, secured, relays) >= Required(index, relays);
    }

    void Accept(int index, int kills)
    {
        if (!contracts[index].accepted)
        {
            contracts[index].accepted = true;
            contracts[index].baselineKills = kills;
        }
    }

    int Claim(int index, int kills, int secured, int relays)
    {
        if (!Ready(index, kills, secured, relays))
            return 0;
        contracts[index].claimed = true;
        if (index == 1)
            salvage -= 5;
        credits += 60 + index * 20;
        return 100 + index * 25;
    }

    bool Finished() const
    {
        return contracts[0].claimed && contracts[1].claimed && contracts[2].claimed;
    }
};
