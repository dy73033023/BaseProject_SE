#include "stdafx.h"
#include "TutorialGame.h"
#include "VillageEnvironment.h"

// Compatibility name for older callers. The active design starts in the open-world village.
TutorialGame::TutorialGame(Renderer& renderer) : LevelOneGame(renderer, 401021, MakeVillageDefinition())
{
}
