#pragma once
#include "Renderer.h"
#include <Windows.h>
#include <map>
#include <string>

// Uses the installed Windows Korean font; no external font asset is required.
// Must be created and destroyed while the OpenGL compatibility context is current.
class KoreanText
{
public:
    explicit KoreanText(int pixelHeight = 16);
    ~KoreanText();
    KoreanText(const KoreanText&) = delete;
    KoreanText& operator=(const KoreanText&) = delete;

    bool IsInitialized() const
    {
        return font != nullptr;
    }

    void BeginFrame()
    {
        frameCalls = 0;
    }

    std::uint64_t FrameCalls() const
    {
        return frameCalls;
    }

    void Draw(int x, int baseline, int screenHeight, const std::wstring& text, Color color);
    int MeasureWidth(const std::wstring& text) const;

private:
    GLuint Glyph(wchar_t character);
    HFONT font = nullptr;
    std::uint64_t frameCalls = 0;
    std::map<wchar_t, GLuint> glyphs;
};
