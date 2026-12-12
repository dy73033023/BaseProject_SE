#pragma once
#include <algorithm>
#include <array>
#include <string>

// Shared exploration and contract progress, retained across travel and checkpoints.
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
    std::array<bool, 3> defendedRelays = {};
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

    static const wchar_t* Purpose(int index)
    {
        const wchar_t* purposes[] = {L"주민과 보급대가 오갈 수 있도록 마을 밖의 위협을 줄인다.",
                                     L"끊긴 보급을 대신할 물자를 폐허에서 찾아 주민에게 전달한다.",
                                     L"흩어진 거점을 연결해 고립된 마을의 연락을 되살린다."};
        return purposes[index];
    }

    static const wchar_t* Outcome(int index)
    {
        const wchar_t* outcomes[] = {L"토벌 보고 접수 · 외곽 경계 지원 완료. 재침공에 대비한 반복 토벌 가능.",
                                     L"물자 인계 완료 · 주민에게 필요한 보급을 확보했다.",
                                     L"통신 복구 보고 완료 · 거점들이 다시 응답하기 시작했다."};
        return outcomes[index];
    }

    int ReportedCount() const
    {
        return int(std::count_if(contracts.begin(), contracts.end(),
                                 [](const Contract& contract)
                                 {
                                     return contract.claimed;
                                 }));
    }

    int DefenseCount() const
    {
        return int(std::count(defendedRelays.begin(), defendedRelays.end(), true));
    }

    bool ClaimDefense(int slot)
    {
        if (slot < 0 || slot >= int(defendedRelays.size()) || !recoveredRelays[slot] || defendedRelays[slot])
            return false;
        defendedRelays[slot] = true;
        credits += 50;
        salvage += 2;
        return true;
    }

    const wchar_t* OperationSummary() const
    {
        return Finished()            ? L"변경 작전 완료 · 경계 지원, 물자 전달, 통신 복구를 모두 보고했습니다."
               : ReportedCount() > 0 ? L"마을의 기반을 회복하는 중입니다. 남은 담당자에게 결과를 보고하십시오."
                                     : L"고립된 마을을 지원하십시오. 세 의뢰는 순서와 관계없이 병행할 수 있습니다.";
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
