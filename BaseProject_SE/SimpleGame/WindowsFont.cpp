#include "stdafx.h"
#define NOMINMAX
#include <windows.h>
#include "WindowsFont.h"
#include "Profiler.h"
#include <iostream>

namespace
{
    HFONT CreateKoreanFont(const wchar_t* face)
    {
        HFONT font = CreateFontW(-22, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                 CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, face);
        HDC dc = CreateCompatibleDC(nullptr);
        if (!font || !dc)
        {
            if (font)
                DeleteObject(font);
            if (dc)
                DeleteDC(dc);
            return nullptr;
        }
        HGDIOBJ old = SelectObject(dc, font);
        WORD glyphs[2] = {};
        const DWORD result = GetGlyphIndicesW(dc, L"한글", 2, glyphs, GGI_MARK_NONEXISTING_GLYPHS);
        SelectObject(dc, old);
        DeleteDC(dc);
        if (result == GDI_ERROR || glyphs[0] == 0xffff || glyphs[1] == 0xffff)
        {
            DeleteObject(font);
            return nullptr;
        }
        return font;
    }
} // namespace

WindowsFont::WindowsFont()
{
    font = CreateKoreanFont(L"Malgun Gothic");
    if (font)
    {
        Profiler::Get().Metadata("text.font_family", "Malgun Gothic");
        return;
    }
    wchar_t executable[32768] = {};
    GetModuleFileNameW(nullptr, executable, 32768);
    const std::wstring path(executable);
    const std::wstring base = path.substr(0, path.find_last_of(L"\\/") + 1);
    const std::wstring candidates[] = {base + L"Assets\\Fonts\\NanumGothic-Regular.ttf",
                                       L"Assets\\Fonts\\NanumGothic-Regular.ttf"};
    for (const auto& candidate : candidates)
    {
        if (AddFontResourceExW(candidate.c_str(), FR_PRIVATE, nullptr) == 0)
            continue;
        registeredFile = candidate;
        font = CreateKoreanFont(L"NanumGothic");
        if (font)
        {
            Profiler::Get().Metadata("text.font_family", "NanumGothic (bundled fallback)");
            return;
        }
        RemoveFontResourceExW(candidate.c_str(), FR_PRIVATE, nullptr);
        registeredFile.clear();
    }
    std::cerr << "Korean font unavailable. Copy Assets/Fonts/NanumGothic-Regular.ttf beside the executable.\n";
}

WindowsFont::~WindowsFont()
{
    if (font)
        DeleteObject(static_cast<HFONT>(font));
    if (!registeredFile.empty())
        RemoveFontResourceExW(registeredFile.c_str(), FR_PRIVATE, nullptr);
}
