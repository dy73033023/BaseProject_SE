#include "stdafx.h"
#include "GameWindow.h"
#define GLFW_EXPOSE_NATIVE_WIN32
#include "ThirdParty/glfw-3.4/include/GLFW/glfw3native.h"
#include <iostream>

GameWindow::GameWindow(int width, int height, const char* title, bool visible)
{
    glfwSetErrorCallback(
        [](int code, const char* description)
        {
            std::cerr << "GLFW " << code << ": " << description << '\n';
        });
    initialized = glfwInit() == GLFW_TRUE;
    if (!initialized)
        return;
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_DOUBLEBUFFER, GLFW_TRUE);
    glfwWindowHint(GLFW_VISIBLE, visible ? GLFW_TRUE : GLFW_FALSE);
    // Multisampling/depth/stencil belong to the unchanged offscreen renderer.
    glfwWindowHint(GLFW_SAMPLES, 0);
    glfwWindowHint(GLFW_DEPTH_BITS, 0);
    glfwWindowHint(GLFW_STENCIL_BITS, 0);
    glfwWindowHint(GLFW_SRGB_CAPABLE, GLFW_FALSE);
    glfwWindowHint(GLFW_SCALE_TO_MONITOR, GLFW_FALSE);
    window = glfwCreateWindow(width, height, title, nullptr, nullptr);
    if (!window)
        return;
    glfwMakeContextCurrent(window);
    glewExperimental = GL_TRUE;
    if (glewInit() != GLEW_OK || !GLEW_VERSION_3_3)
    {
        std::cerr << "OpenGL 3.3 / GLEW initialization failed.\n";
        glfwDestroyWindow(window);
        window = nullptr;
        return;
    }
    while (glGetError() != GL_NO_ERROR)
    {
    }
}

GameWindow::~GameWindow()
{
    if (window)
        glfwDestroyWindow(window);
    if (initialized)
        glfwTerminate();
}

void* GameWindow::NativeHandle() const
{
    return window ? glfwGetWin32Window(window) : nullptr;
}
