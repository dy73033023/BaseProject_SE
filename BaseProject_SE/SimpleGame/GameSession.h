#pragma once
#include "LevelOneGame.h"
#include "TutorialGame.h"
#include <memory>

// Both environments use the same gameplay runtime and retain state while switching.
class GameSession
{
  public:
    explicit GameSession(Renderer& target) : renderer(target), level(target)
    {
    }

    void Update(float dt)
    {
        if (tutorialActive)
        {
            tutorial->Update(dt);
        }
        else
        {
            level.Update(dt);
        }
    }

    void Draw()
    {
        if (tutorialActive)
        {
            tutorial->Draw();
        }
        else
        {
            level.Draw();
        }
    }

    void Key(unsigned char key, bool down)
    {
        if (key == '\t')
        {
            if (down)
            {
                ClearInput();
                if (!tutorial)
                {
                    tutorial.reset(new TutorialGame(renderer));
                }
                tutorialActive = !tutorialActive;
            }
            return;
        }

        if (tutorialActive)
        {
            tutorial->Key(key, down);
        }
        else
        {
            level.Key(key, down);
        }
    }

    void Mouse(int button, bool down)
    {
        if (tutorialActive)
        {
            tutorial->Mouse(button, down);
        }
        else
        {
            level.Mouse(button, down);
        }
    }

    void Aim(Vec2 position)
    {
        if (tutorialActive)
        {
            tutorial->Aim(position);
        }
        else
        {
            level.Aim(position);
        }
    }

    void ClearInput()
    {
        level.ClearInput();
        if (tutorial)
        {
            tutorial->ClearInput();
        }
    }

  private:
    Renderer& renderer;
    LevelOneGame level;
    std::unique_ptr<TutorialGame> tutorial;
    bool tutorialActive = false;
};
