#pragma once
#ifndef GLFW_INCLUDE_NONE
#define GLFW_INCLUDE_NONE
#endif
#include "ThirdParty/glfw-3.4/include/GLFW/glfw3.h"
#include <array>

namespace WindowInput
{
    // Gameplay consumes ASCII key identities, not layout-dependent text/IME events.
    inline int GameplayKey(int key)
    {
        if (key >= GLFW_KEY_A && key <= GLFW_KEY_Z)
            return 'a' + key - GLFW_KEY_A;
        if (key >= GLFW_KEY_0 && key <= GLFW_KEY_9)
            return '0' + key - GLFW_KEY_0;
        switch (key)
        {
        case GLFW_KEY_F5:
            return 128;
        case GLFW_KEY_F9:
            return 129;
        case GLFW_KEY_ESCAPE:
            return 27;
        case GLFW_KEY_TAB:
            return '\t';
        case GLFW_KEY_ENTER:
            return '\r';
        case GLFW_KEY_SPACE:
            return ' ';
        default:
            return -1;
        }
    }

    inline std::array<double, 2> FramebufferCursor(double x, double y, int width, int height, int framebufferWidth,
                                                   int framebufferHeight)
    {
        return {{width > 0 ? x * framebufferWidth / width : 0, height > 0 ? y * framebufferHeight / height : 0}};
    }
} // namespace WindowInput
