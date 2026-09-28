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
};

class LevelEnvironment
{
  public:
    virtual ~LevelEnvironment() = default;
    virtual void Build() = 0;
};

struct LevelDefinition
{
    std::string id = "kadaku_hunt";
    std::wstring title = L"첫 레벨 · 카다쿠 외곽 사냥 구역";
    std::wstring description = L"티라니드를 처치하고 보급품을 수집하여 성장하십시오.";
    std::wstring marineAsset = L"titus-deathwatch-walk.png";
    std::wstring enemyAsset = L"tyranids-walk.png";
    std::wstring environmentAsset = L"kadaku-environment.png";
    std::function<std::unique_ptr<LevelEnvironment>(LevelEnvironmentContext)> createEnvironment;
};
