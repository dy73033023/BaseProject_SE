#pragma once
#include "LevelOneGame.h"

struct CheckpointRecord
{
    LevelOneGame::PlayerProgress progress{};
    unsigned int battleSeed = 0;
    int town = 0;
};

// Versioned, bounded text payload with checksum. No raw C++ struct dumps.
class CheckpointStore
{
  public:
    static std::wstring DefaultPath();
    static bool Encode(const CheckpointRecord& record, std::string& bytes);
    static bool Decode(const std::string& bytes, CheckpointRecord& record);
    static bool Save(const std::wstring& path, const CheckpointRecord& record);
    static bool Load(const std::wstring& path, CheckpointRecord& record, bool& recovered);
};
