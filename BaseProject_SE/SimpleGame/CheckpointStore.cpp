#include "stdafx.h"
#define NOMINMAX
#include <windows.h>
#include "CheckpointStore.h"
#include <cmath>
#include <fstream>
#include <iomanip>
#include <limits>
#include <locale>
#include <sstream>

namespace
{
    unsigned int Checksum(const std::string& value)
    {
        unsigned int hash = 2166136261u;
        for (unsigned char byte : value)
            hash = (hash ^ byte) * 16777619u;
        return hash;
    }

    bool Valid(const CheckpointRecord& r)
    {
        const auto& p = r.progress;
        const auto& a = p.activities;
        if (r.town < 0 || r.town >= 5 || !a.discovered[r.town] || p.level < 1 || p.level > 5)
            return false;
        for (int value : {p.experience, p.totalExperience, p.points, p.kills, p.power, p.vitality, p.protection,
                          a.credits, a.salvage, a.bountyBaseline, a.bountiesCompleted})
            if (value < 0 || value > 100000000)
                return false;
        if (p.power + p.vitality + p.protection + p.points != p.level - 1 ||
            p.experience >= (p.level == 5 ? 1 : 100 + (p.level - 1) * 50) || p.totalExperience < p.experience ||
            a.bountyBaseline > p.kills)
            return false;
        if (p.magazine < 0 || p.magazine > 24 || p.reserve < 0 || p.reserve > 240 || p.grenades < 0 || p.grenades > 5)
            return false;
        if (!std::isfinite(p.health) || !std::isfinite(p.armor) || p.health <= 0 || p.armor < 0 ||
            p.health > 100 + (p.level - 1) * 15 + p.vitality * 20 ||
            p.armor > 100 + (p.level - 1) * 10 + p.protection * 20)
            return false;
        int relays = 0;
        for (bool secured : a.recoveredRelays)
            relays += secured ? 1 : 0;
        for (size_t index = 0; index < a.defendedRelays.size(); ++index)
            if (a.defendedRelays[index] && !a.recoveredRelays[index])
                return false;
        if (a.securedRelays != relays)
            return false;
        for (const auto& contract : a.contracts)
            if ((contract.claimed && !contract.accepted) || contract.baselineKills < 0 ||
                contract.baselineKills > p.kills)
                return false;
        return !a.bountyAccepted || a.contracts[0].claimed;
    }

    bool Boolean(std::istream& input, bool& value)
    {
        int number = -1;
        if (!(input >> number) || number < 0 || number > 1)
            return false;
        value = number == 1;
        return true;
    }

    bool Read(const std::wstring& path, CheckpointRecord& record)
    {
        std::ifstream input(path, std::ios::binary | std::ios::ate);
        if (!input || input.tellg() <= 0 || input.tellg() > 4096)
            return false;
        std::string bytes(static_cast<size_t>(input.tellg()), '\0');
        input.seekg(0);
        return bool(input.read(&bytes[0], bytes.size())) && CheckpointStore::Decode(bytes, record);
    }
} // namespace

std::wstring CheckpointStore::DefaultPath()
{
    wchar_t folder[32768] = {};
    const DWORD length = GetEnvironmentVariableW(L"LOCALAPPDATA", folder, 32768);
    if (length == 0 || length >= 32768)
        return {};
    const std::wstring directory = std::wstring(folder) + L"\\KadakuRPG";
    if (!CreateDirectoryW(directory.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS)
        return {};
    return directory + L"\\checkpoint-v1.dat";
}

bool CheckpointStore::Encode(const CheckpointRecord& r, std::string& bytes)
{
    if (!Valid(r))
        return false;
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << std::setprecision(std::numeric_limits<float>::max_digits10);
    const auto& p = r.progress;
    const auto& a = p.activities;
    out << r.town << ' ' << r.battleSeed << ' ';
    for (int value : {p.level, p.experience, p.totalExperience, p.points, p.kills, p.power, p.vitality, p.protection,
                      p.magazine, p.reserve, p.grenades})
        out << value << ' ';
    out << p.health << ' ' << p.armor << ' ' << a.credits << ' ' << a.salvage << ' ' << a.securedRelays << ' '
        << a.bountyAccepted << ' ' << a.bountyBaseline << ' ' << a.bountiesCompleted << ' ';
    for (const auto& c : a.contracts)
        out << c.accepted << ' ' << c.claimed << ' ' << c.baselineKills << ' ';
    for (bool value : a.discovered)
        out << value << ' ';
    for (bool value : a.recoveredRelays)
        out << value << ' ';
    for (bool value : a.recoveredCaches)
        out << value << ' ';
    for (bool value : a.defendedRelays)
        out << value << ' ';
    const std::string payload = out.str();
    bytes = "KADAKU_CHECKPOINT 2\n" + std::to_string(payload.size()) + " " + std::to_string(Checksum(payload)) + "\n" +
            payload;
    return true;
}

bool CheckpointStore::Decode(const std::string& bytes, CheckpointRecord& record)
{
    if (bytes.size() > 4096)
        return false;
    std::istringstream header(bytes);
    header.imbue(std::locale::classic());
    std::string magic;
    unsigned int version = 0, hash = 0;
    size_t size = 0;
    if (!(header >> magic >> version >> size >> hash) || magic != "KADAKU_CHECKPOINT" ||
        (version != 1 && version != 2) || size > 4000 || header.get() != '\n')
        return false;
    const std::string payload((std::istreambuf_iterator<char>(header)), std::istreambuf_iterator<char>());
    if (payload.size() != size || Checksum(payload) != hash)
        return false;
    std::istringstream in(payload);
    in.imbue(std::locale::classic());
    CheckpointRecord next{};
    auto& p = next.progress;
    auto& a = p.activities;
    if (!(in >> next.town >> next.battleSeed >> p.level >> p.experience >> p.totalExperience >> p.points >> p.kills >>
          p.power >> p.vitality >> p.protection >> p.magazine >> p.reserve >> p.grenades >> p.health >> p.armor >>
          a.credits >> a.salvage >> a.securedRelays) ||
        !Boolean(in, a.bountyAccepted) || !(in >> a.bountyBaseline >> a.bountiesCompleted))
        return false;
    for (auto& c : a.contracts)
        if (!Boolean(in, c.accepted) || !Boolean(in, c.claimed) || !(in >> c.baselineKills))
            return false;
    for (auto& value : a.discovered)
        if (!Boolean(in, value))
            return false;
    for (auto& value : a.recoveredRelays)
        if (!Boolean(in, value))
            return false;
    for (auto& value : a.recoveredCaches)
        if (!Boolean(in, value))
            return false;
    // Version 1 has no defense rewards. Its existing progress remains unchanged.
    if (version >= 2)
        for (auto& value : a.defendedRelays)
            if (!Boolean(in, value))
                return false;
    in >> std::ws;
    if (!in.eof() || !Valid(next))
        return false;
    record = next; // Do not mutate live state until the whole record validates.
    return true;
}

bool CheckpointStore::Save(const std::wstring& path, const CheckpointRecord& record)
{
    std::string bytes;
    if (path.empty() || !Encode(record, bytes))
        return false;
    const std::wstring temporary = path + L".tmp", backup = path + L".bak";
    {
        std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
        output.write(bytes.data(), bytes.size());
        output.flush();
        if (!output)
            return false;
    }
    CheckpointRecord previous{};
    if (Read(path, previous) && !CopyFileW(path.c_str(), backup.c_str(), FALSE))
    {
        DeleteFileW(temporary.c_str());
        return false;
    }
    if (MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        return true;
    DeleteFileW(temporary.c_str());
    return false;
}

bool CheckpointStore::Load(const std::wstring& path, CheckpointRecord& record, bool& recovered)
{
    recovered = false;
    if (path.empty())
        return false;
    if (Read(path, record))
        return true;
    recovered = Read(path + L".bak", record);
    return recovered;
}
