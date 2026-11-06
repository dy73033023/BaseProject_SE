#pragma once
#include <string>

// GDI rasterization remains identical on PCs with Malgun Gothic installed.
// A privately registered bundled font supplies Korean on other Windows installs.
class WindowsFont
{
  public:
    WindowsFont();
    ~WindowsFont();
    WindowsFont(const WindowsFont&) = delete;
    WindowsFont& operator=(const WindowsFont&) = delete;

    void* Handle() const
    {
        return font;
    }

    bool Ready() const
    {
        return font != nullptr;
    }

  private:
    void* font = nullptr;
    std::wstring registeredFile;
};
