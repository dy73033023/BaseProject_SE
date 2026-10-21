#pragma once
#include "LevelOneGame.h"
#include "VillageEnvironment.h"
#include "Profiler.h"
#include <memory>

// Resident town and battlefield retain their actors; one player progression travels between them.
class GameSession
{
  public:
    explicit GameSession(Renderer& renderer) : renderer(renderer), village(renderer, 401021, MakeVillageDefinition())
    {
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
                battlefield.reset(new LevelOneGame(renderer));
            inBattle = !inBattle;
            Active().ApplyProgress(progress, true);
        }
    }

    void Draw()
    {
        Active().Draw();
    }

    void Key(unsigned char key, bool down)
    {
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

    LevelOneGame& Active()
    {
        return inBattle ? *battlefield : village;
    }
};
