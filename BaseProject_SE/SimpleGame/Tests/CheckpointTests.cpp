#define NOMINMAX
#include <windows.h>
#include "../CheckpointStore.h"
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>

void Require(bool value, const char* message)
{
    if (!value)
        throw std::runtime_error(message);
}

std::string Envelope(int version, const std::string& payload)
{
    unsigned int hash = 2166136261u;
    for (unsigned char byte : payload)
        hash = (hash ^ byte) * 16777619u;
    return "KADAKU_CHECKPOINT " + std::to_string(version) + "\n" + std::to_string(payload.size()) + " " +
           std::to_string(hash) + "\n" + payload;
}

int main()
{
    wchar_t directory[MAX_PATH] = {}, filename[MAX_PATH] = {};
    GetTempPathW(MAX_PATH, directory);
    if (!GetTempFileNameW(directory, L"kdr", 0, filename))
        return 1;
    const std::wstring path(filename);
    int result = 0;
    try
    {
        CheckpointRecord record{};
        auto& p = record.progress;
        p.level = 1;
        p.health = 83.375f;
        p.armor = 50;
        p.magazine = 24;
        p.reserve = 144;
        p.grenades = 3;
        p.activities.discovered[0] = true;
        p.activities.credits = 20;
        p.activities.recoveredRelays[1] = true;
        p.activities.defendedRelays[1] = true;
        p.activities.securedRelays = 1;
        p.activities.recoveredCaches[11] = true;
        record.battleSeed = 0xffffffffu;
        std::string bytes;
        Require(CheckpointStore::Encode(record, bytes), "Valid record rejected");
        CheckpointRecord decoded{};
        Require(CheckpointStore::Decode(bytes, decoded) && decoded.progress.health == p.health &&
                    decoded.battleSeed == record.battleSeed && decoded.progress.activities.recoveredCaches[11] &&
                    decoded.progress.activities.recoveredRelays[1] && decoded.progress.activities.defendedRelays[1],
                "Record round trip lost state");
        const auto payloadStart = bytes.find('\n', bytes.find('\n') + 1) + 1;
        const std::string payload = bytes.substr(payloadStart);
        const std::string legacy = Envelope(1, payload.substr(0, payload.size() - 6));
        Require(CheckpointStore::Decode(legacy, decoded) && decoded.progress.health == p.health &&
                    decoded.progress.activities.credits == 20 && decoded.progress.activities.recoveredRelays[1] &&
                    !decoded.progress.activities.defendedRelays[1],
                "Version 1 migration lost progress or invented a defense reward");
        Require(CheckpointStore::Decode(bytes, decoded), "Cannot restore version 2 fixture");
        Require(!CheckpointStore::Decode(Envelope(2, payload.substr(0, payload.size() - 2)), decoded),
                "Missing defense flags accepted with a valid checksum");
        Require(!CheckpointStore::Decode(Envelope(2, payload + "0 "), decoded), "Trailing fields accepted");
        p.activities.defendedRelays[0] = true;
        Require(!CheckpointStore::Encode(record, bytes), "Unrecovered relay has a defense reward");
        p.activities.defendedRelays[0] = false;
        Require(CheckpointStore::Encode(record, bytes), "Cannot restore valid fixture");
        std::string damaged = bytes;
        damaged.back() ^= 1;
        Require(!CheckpointStore::Decode(damaged, decoded) && decoded.progress.health == p.health,
                "Checksum failure changed caller state");
        Require(!CheckpointStore::Decode(bytes.substr(0, bytes.size() - 1), decoded), "Truncated record accepted");
        damaged = bytes;
        damaged[18] = '9';
        Require(!CheckpointStore::Decode(damaged, decoded), "Unknown version accepted");
        p.health = std::numeric_limits<float>::quiet_NaN();
        Require(!CheckpointStore::Encode(record, damaged), "Non-finite health accepted");
        p.health = 83.375f;
        p.points = 99;
        Require(!CheckpointStore::Encode(record, damaged), "Invalid stat allocation accepted");
        p.points = 0;
        Require(CheckpointStore::Save(path, record), "Initial save failed");
        p.activities.credits = 40;
        Require(CheckpointStore::Save(path, record), "Atomic replacement failed");
        bool recovered = false;
        Require(CheckpointStore::Load(path, decoded, recovered) && !recovered &&
                    decoded.progress.activities.credits == 40,
                "Primary save did not load");
        SetFileAttributesW((path + L".bak").c_str(), FILE_ATTRIBUTE_READONLY);
        p.activities.credits = 60;
        Require(!CheckpointStore::Save(path, record), "Read-only backup was overwritten");
        Require(CheckpointStore::Load(path, decoded, recovered) && decoded.progress.activities.credits == 40,
                "Failed save damaged primary record");
        SetFileAttributesW((path + L".bak").c_str(), FILE_ATTRIBUTE_NORMAL);
        {
            std::ofstream broken(path, std::ios::binary | std::ios::trunc);
            broken << "corrupt";
        }
        Require(CheckpointStore::Load(path, decoded, recovered) && recovered &&
                    decoded.progress.activities.credits == 20,
                "Backup recovery failed");
        DeleteFileW((path + L".bak").c_str());
        Require(!CheckpointStore::Load(path, decoded, recovered) && decoded.progress.activities.credits == 20,
                "Invalid load mutated the current record");
        std::cout << "Checkpoint round trip, checksum, bounds, atomic replacement and backup recovery passed.\n";
    }
    catch (const std::exception& e)
    {
        std::cerr << e.what() << '\n';
        result = 1;
    }
    SetFileAttributesW((path + L".bak").c_str(), FILE_ATTRIBUTE_NORMAL);
    DeleteFileW(path.c_str());
    DeleteFileW((path + L".bak").c_str());
    DeleteFileW((path + L".tmp").c_str());
    return result;
}
