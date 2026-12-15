#pragma once
// Shared look: colors for light and dark mode and small GDI+ helpers used by the panel and the hover card.
#include <windows.h>
#include <gdiplus.h>

#include <string>

namespace draw {

struct Theme
{
    Gdiplus::Color bg, card, border, text, sub, track, green, amber, red, blue, hover;
};

struct Fonts
{
    Gdiplus::FontFamily ui{L"Segoe UI"};
    Gdiplus::FontFamily semi{L"Segoe UI Semibold"};
    Gdiplus::FontFamily icons{L"Segoe MDL2 Assets"};
};

Theme CurrentTheme(); // follows "SystemUsesLightTheme" (the taskbar's mode)
Gdiplus::Color WithAlpha(const Gdiplus::Color &c, BYTE a);
Gdiplus::Color LevelColor(const Theme &t, int percent, bool charging);
const wchar_t *KindGlyph(const std::string &kind); // Segoe MDL2 Assets glyph for a device kind

void RoundRectPath(Gdiplus::GraphicsPath &p, const Gdiplus::RectF &r, float radius);
void FillRound(Gdiplus::Graphics &g, const Gdiplus::RectF &r, float radius, const Gdiplus::Color &c);
// Single line, ellipsis when too long.
void Text(Gdiplus::Graphics &g, const std::wstring &s, const Gdiplus::Font &f, const Gdiplus::Color &c,
          const Gdiplus::RectF &r, Gdiplus::StringAlignment h = Gdiplus::StringAlignmentNear,
          Gdiplus::StringAlignment v = Gdiplus::StringAlignmentNear);
float TextWidth(Gdiplus::Graphics &g, const std::wstring &s, const Gdiplus::Font &f);

} // namespace draw
