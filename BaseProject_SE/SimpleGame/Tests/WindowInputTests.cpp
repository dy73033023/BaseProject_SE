#include "../WindowInput.h"
#include <cmath>
#include <cstdlib>
#include <iostream>

int main()
{
    for (int key = GLFW_KEY_A; key <= GLFW_KEY_Z; ++key)
        if (WindowInput::GameplayKey(key) != 'a' + key - GLFW_KEY_A)
            return EXIT_FAILURE;
    for (int key = GLFW_KEY_0; key <= GLFW_KEY_9; ++key)
        if (WindowInput::GameplayKey(key) != '0' + key - GLFW_KEY_0)
            return EXIT_FAILURE;
    if (WindowInput::GameplayKey(GLFW_KEY_ESCAPE) != 27 || WindowInput::GameplayKey(GLFW_KEY_TAB) != '\t' ||
        WindowInput::GameplayKey(GLFW_KEY_ENTER) != '\r' || WindowInput::GameplayKey(GLFW_KEY_SPACE) != ' ' ||
        WindowInput::GameplayKey(GLFW_KEY_UNKNOWN) != -1 || WindowInput::GameplayKey(GLFW_KEY_LEFT_SHIFT) != -1)
        return EXIT_FAILURE;
    for (double scale : {1., 1.25, 1.5, 2.})
    {
        const auto p = WindowInput::FramebufferCursor(640, 400, 1280, 800, int(1280 * scale), int(800 * scale));
        if (std::abs(p[0] - 640 * scale) > .001 || std::abs(p[1] - 400 * scale) > .001)
            return EXIT_FAILURE;
    }
    if (WindowInput::GameplayKey(GLFW_KEY_F5) != 128 || WindowInput::GameplayKey(GLFW_KEY_F9) != 129)
        return EXIT_FAILURE;
    const auto minimized = WindowInput::FramebufferCursor(100, 100, 0, 0, 0, 0);
    if (minimized[0] != 0 || minimized[1] != 0)
        return EXIT_FAILURE;
    std::cout << "GLFW gameplay key mapping and 100/125/150/200% DPI cursor checks passed.\n";
    return EXIT_SUCCESS;
}
