#pragma once
#include "Dependencies/glew.h"
#ifndef GLFW_INCLUDE_NONE
#define GLFW_INCLUDE_NONE
#endif
#include "ThirdParty/glfw-3.4/include/GLFW/glfw3.h"

// Own the native window/context longer than every renderer and GPU resource.
class GameWindow
{
  public:
    GameWindow(int width, int height, const char* title, bool visible = true);
    ~GameWindow();
    GameWindow(const GameWindow&) = delete;
    GameWindow& operator=(const GameWindow&) = delete;

    GLFWwindow* Handle() const
    {
        return window;
    }

    void* NativeHandle() const;

  private:
    bool initialized = false;
    GLFWwindow* window = nullptr;
};
