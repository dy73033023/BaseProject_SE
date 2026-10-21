#pragma once
#include "ActorCollection.h"
#include "LevelMap.h"
#include <functional>
#include <memory>

// Levels provide scenery and map data. Input, combat and progression belong to LevelOneGame.
struct LevelEnvironmentContext
{
    Renderer& renderer;
    SceneGraph& scene;
    Actor& root;
    LevelMap& map;
    const Vec2& player;
    const Vec2& camera;
    const float& time;
    GLuint environmentAtlas;
    GLuint settlementAtlas = 0;
};

class LevelEnvironment
{
  public:
    virtual ~LevelEnvironment() = default;
    virtual void Build() = 0;
};

struct MonitorRegion
{
    std::string id;
    std::wstring name;
    Vec2 minimum, maximum;
};

struct LevelDefinition
{
    bool safeVillage = false;
    Vec2 transportPosition;
    std::vector<MonitorRegion> monitorRegions;
    std::string id = "kadaku_battlefield";
    std::wstring title = L"카다쿠 변경 · 티라니드 전장";
    std::wstring description = L"집결지의 의뢰를 받아 폐허를 수색하고 끊어진 통신망을 복구하십시오.";
    std::wstring marineAsset = L"titus-deathwatch-walk.png";
    std::wstring enemyAsset = L"tyranids-walk.png";
    std::wstring environmentAsset = L"kadaku-environment.png";
    std::function<std::unique_ptr<LevelEnvironment>(LevelEnvironmentContext)> createEnvironment;
};
