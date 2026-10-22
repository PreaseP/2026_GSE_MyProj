#include "stdafx.h"
#include "KoreanText.h"

KoreanText::KoreanText(int pixelHeight)
{
    font =
        CreateFontW(-pixelHeight, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, HANGEUL_CHARSET, OUT_TT_PRECIS,
                    CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Malgun Gothic");
}

KoreanText::~KoreanText()
{
    for (const auto& glyph : glyphs)
    {
        glDeleteLists(glyph.second, 1);
    }

    if (font)
    {
        DeleteObject(font);
    }
}

GLuint KoreanText::Glyph(wchar_t character)
{
    const auto found = glyphs.find(character);

    if (found != glyphs.end())
    {
        return found->second;
    }

    if (!font)
    {
        return 0;
    }

    HDC dc = wglGetCurrentDC();

    if (!dc)
    {
        return 0;
    }

    HGDIOBJ previous = SelectObject(dc, font);

    if (!previous || previous == HGDI_ERROR)
    {
        return 0;
    }

    const GLuint list = glGenLists(1);
    const bool ok = list && wglUseFontBitmapsW(dc, static_cast<DWORD>(character), 1, list);
    SelectObject(dc, previous);

    if (!ok)
    {
        if (list)
        {
            glDeleteLists(list, 1);
        }

        return 0;
    }

    glyphs.emplace(character, list);
    return list;
}

int KoreanText::MeasureWidth(const std::wstring& text) const
{
    HDC dc = wglGetCurrentDC();
    if (!dc || !font)
    {
        return 0;
    }
    HGDIOBJ previous = SelectObject(dc, font);
    if (!previous || previous == HGDI_ERROR)
    {
        return 0;
    }
    SIZE size = {};
    const bool ok = GetTextExtentPoint32W(dc, text.data(), static_cast<int>(text.size()), &size) != FALSE;
    SelectObject(dc, previous);
    return ok ? size.cx : 0;
}

void KoreanText::Draw(int x, int baseline, int screenHeight, const std::wstring& text, Color color)
{
    glColor3f(color.r, color.g, color.b);
    glWindowPos2i(x, screenHeight - baseline);
    // Cache by Unicode character, not by full line: changing status numbers stay bounded.
    for (wchar_t character : text)
    {
        GLuint glyph = Glyph(character);

        if (!glyph)
        {
            glyph = Glyph(L'?');
        }

        if (glyph)
        {
            glCallList(glyph);
            ++frameCalls;
        }
    }
}
