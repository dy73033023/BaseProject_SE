#pragma once
#include "LevelOneGame.h"

// A level definition only: all gameplay and keys are inherited without overrides.
class TutorialGame final : public LevelOneGame
{
  public:
    explicit TutorialGame(Renderer& renderer);
};
