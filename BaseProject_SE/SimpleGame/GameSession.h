#pragma once
#include "LevelOneGame.h"
#include "VillageEnvironment.h"
#include "Profiler.h"
#include "CheckpointStore.h"
#include <memory>

// Resident town and battlefield retain their actors; one player progression travels between them.
class GameSession
{
  public:
    explicit GameSession(Renderer& renderer, bool enablePersistence = true)
        : renderer(renderer), village(renderer, 401021, MakeVillageDefinition()), persistence(enablePersistence)
    {
        if (persistence)
        {
            recordPath = CheckpointStore::DefaultPath();
            LoadRecord(false);
        }
    }

    ~GameSession()
    {
        try
        {
            if (persistence && autosaveEnabled)
                SaveRecord(false);
        }
        catch (...)
        {
        } // A failed disk write must not interrupt shutdown.
    }

    void Update(float dt)
    {
        Active().Update(dt);
        if (inBattle)
        {
            village.ApplyProgress(battlefield->CaptureProgress(), false);
            village.UpdateResidents(dt);
        }
        else if (battlefield)
            battlefield->ApplyProgress(village.CaptureProgress(), false);
        if (Active().ConsumeTravelRequest())
        {
            PROFILE_SCOPE("world.travel");
            const auto progress = Active().CaptureProgress();
            ClearInput();
            if (!battlefield)
                battlefield.reset(new LevelOneGame(renderer, battleSeed));
            battleSeed = battlefield->MapSeed();
            if (!inBattle && persistence && autosaveEnabled)
                SaveRecord(false);
            inBattle = !inBattle;
            Active().ApplyProgress(progress, true);
            if (!inBattle && persistence && autosaveEnabled)
                SaveRecord(false);
        }
        recordTime += dt;
        if (persistence && autosaveEnabled && recordTime >= 30 && Active().RecordTown() >= 0)
        {
            recordTime = 0;
            SaveRecord(false);
        }
    }

    void Draw()
    {
        Active().Draw();
    }

    void Key(unsigned char key, bool down)
    {
        if (key == 128 || key == 129)
        {
            bool& held = key == 128 ? saveHeld : loadHeld;
            const bool pressed = down && !held;
            held = down;
            if (pressed)
            {
                if (key == 128)
                    SaveRecord(true);
                else
                    LoadRecord(true);
            }
            return;
        }
        Active().Key(key, down);
    }

    void Mouse(int button, bool down)
    {
        Active().Mouse(button, down);
    }

    void Aim(Vec2 position)
    {
        Active().Aim(position);
    }

    void ClearInput()
    {
        saveHeld = loadHeld = false;
        village.ClearInput();
        if (battlefield)
            battlefield->ClearInput();
    }

    std::string MonitorSnapshot() const
    {
        return village.MonitorSnapshot(!inBattle) + "," +
               (battlefield
                    ? battlefield->MonitorSnapshot(inBattle)
                    : "{\"world_id\":\"kadaku_battlefield\",\"name\":\"카다쿠 "
                      "전장\",\"loaded\":false,\"active\":false,\"state\":\"unloaded\",\"towns\":[],\"entities\":[]}");
    }

  private:
    friend struct GameplayContractTests;
    Renderer& renderer;
    LevelOneGame village;
    std::unique_ptr<LevelOneGame> battlefield;
    bool inBattle = false;
    bool persistence = true, autosaveEnabled = true, saveHeld = false, loadHeld = false;
    unsigned int battleSeed = 0;
    float recordTime = 0;
    std::wstring recordPath;
    std::string lastRecord;

    void SaveRecord(bool manual)
    {
        if (!persistence)
            return;
        const int town = Active().RecordTown();
        if (town < 0)
        {
            if (manual)
                Active().StatusMessage(L"기록은 안전 마을 안에서 가능합니다. 귀환 후 F5를 누르십시오.");
            return;
        }
        PROFILE_SCOPE("save.checkpoint_write");
        CheckpointRecord record{Active().CaptureProgress(), battleSeed, town};
        std::string bytes;
        if (!CheckpointStore::Encode(record, bytes))
        {
            if (manual)
                Active().StatusMessage(L"기록할 수 없는 상태입니다. 잠시 뒤 다시 시도하십시오.");
            return;
        }
        if (bytes == lastRecord && !manual)
            return;
        if (CheckpointStore::Save(recordPath, record))
        {
            lastRecord = bytes;
            autosaveEnabled = true;
            PROFILE_COUNT("save.success_count", 1);
            if (manual)
                Active().StatusMessage(L"거점 기록 완료 · 성장·물자·의뢰·발견 상태 보존 / F9 복원");
        }
        else
        {
            PROFILE_COUNT("save.failure_count", 1);
            if (manual)
                Active().StatusMessage(L"기록 실패 · 저장 폴더 권한과 디스크 공간을 확인하십시오.");
        }
    }

    void LoadRecord(bool manual)
    {
        if (!persistence)
            return;
        if (manual && Active().RecordTown() < 0)
        {
            Active().StatusMessage(L"불러오기는 안전 마을 안에서 가능합니다.");
            return;
        }
        PROFILE_SCOPE("save.checkpoint_read");
        CheckpointRecord record{};
        bool recovered = false;
        if (!CheckpointStore::Load(recordPath, record, recovered))
        {
            // Preserve corrupt files until an explicit manual save replaces them.
            if (!recordPath.empty() && GetFileAttributesW(recordPath.c_str()) != INVALID_FILE_ATTRIBUTES)
            {
                autosaveEnabled = false;
                Active().StatusMessage(L"기록 손상 · 원본 보존 중 / F5로 새 기록을 만들 수 있습니다.");
            }
            else if (manual)
                Active().StatusMessage(L"저장된 거점 기록이 없습니다. 마을에서 F5로 기록하십시오.");
            return;
        }
        if (!village.CanRestoreTown(record.town))
            return;
        battlefield.reset();
        inBattle = false;
        battleSeed = record.battleSeed;
        village.ApplyProgress(record.progress, true);
        village.RestoreTown(record.town);
        CheckpointStore::Encode(record, lastRecord);
        autosaveEnabled = true;
        PROFILE_COUNT("save.restore_count", 1);
        village.StatusMessage(recovered ? L"백업 기록 복구 완료 · F5로 현재 상태를 다시 기록하십시오."
                                        : L"거점 기록 복원 · 전투 개체는 재배치되며 일회성 탐험 보상은 유지됩니다.");
    }

    LevelOneGame& Active()
    {
        return inBattle ? *battlefield : village;
    }
};
