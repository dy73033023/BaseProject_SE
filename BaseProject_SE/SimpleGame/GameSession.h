#pragma once
#include "LevelOneGame.h"

// One playable world. Onboarding and activities live inside that world.
class GameSession
{
  public:
    explicit GameSession(Renderer& renderer) : world(renderer) {}
    void Update(float dt) { world.Update(dt); }
    void Draw() { world.Draw(); }
    void Key(unsigned char key, bool down) { world.Key(key, down); }
    void Mouse(int button, bool down) { world.Mouse(button, down); }
    void Aim(Vec2 position) { world.Aim(position); }
    void ClearInput() { world.ClearInput(); }
    std::string MonitorSnapshot() const { return world.MonitorSnapshot(true); }

  private:
    LevelOneGame world;
};
