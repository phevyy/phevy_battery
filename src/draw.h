#pragma once
// Shared look: colors for light and dark mode and small GDI+ helpers used by the panel and the hover card.
#include <windows.h>
#include <gdiplus.h>

#include <string>

namespace draw {

struct Theme
{
    Gdiplus::Color bg, card, border, text, sub, track, green, amber, red, blue, hover, accent, accent2;
};

struct Fonts
{
    Gdiplus::FontFamily ui{L"Segoe UI"};
    Gdiplus::FontFamily semi{L"Segoe UI Semibold"};
    Gdiplus::FontFamily icons{L"Segoe MDL2 Assets"};
};

Theme CurrentTheme(); // follows "SystemUsesLightTheme" (the taskbar's mode) unless SetThemeMode says otherwise
void SetThemeMode(int mode); // 0 = as the taskbar, 1 = light, 2 = dark
Gdiplus::Color WithAlpha(const Gdiplus::Color &c, BYTE a);
Gdiplus::Color LevelColor(const Theme &t, int percent, bool charging);
const wchar_t *KindGlyph(const std::string &kind); // Segoe MDL2 Assets glyph for a device kind

// A back buffer to draw a window into. It is in ordinary memory, not a screen bitmap: GDI+ reads pixels back to
// smooth edges, which is several times slower from video memory.
HBITMAP CreateBackBuffer(int width, int height);
void RoundRectPath(Gdiplus::GraphicsPath &p, const Gdiplus::RectF &r, float radius);
void FillRound(Gdiplus::Graphics &g, const Gdiplus::RectF &r, float radius, const Gdiplus::Color &c);
// Text is drawn by GDI, the way Windows draws its own interface text: glyphs snapped to the pixel grid and
// ClearType (as set in Windows), much crisper than GDI+ text on low-density screens. Sizes round to whole pixels.
//
// Single line, ellipsis when too long (unless `ellipsis` is false: glyphs and measured text). Follows the Graphics' translation (not its clip or scaling).
// Without a LayeredTarget the Graphics must draw on an HDC (an opaque window or memory bitmap).
void Text(Gdiplus::Graphics &g, const std::wstring &s, const Gdiplus::Font &f, const Gdiplus::Color &c,
          const Gdiplus::RectF &r, Gdiplus::StringAlignment h = Gdiplus::StringAlignmentNear,
          Gdiplus::StringAlignment v = Gdiplus::StringAlignmentNear, bool ellipsis = true);
float TextWidth(Gdiplus::Graphics &g, const std::wstring &s, const Gdiplus::Font &f);

// While one exists, Text() draws into this premultiplied 32-bit top-down buffer (that a Graphics also draws
// into, the content of a layered window) instead of through the Graphics' HDC. ClearType blends each glyph
// with what is behind it: where the buffer is not opaque, `behind` stands for what shows through.
// `clearType` false: grayscale smoothing, as Windows 10 draws the taskbar clock.
class LayeredTarget
{
public:
    LayeredTarget(void *bits, int width, int height, COLORREF behind, bool clearType);
    ~LayeredTarget();
    LayeredTarget(const LayeredTarget &) = delete;
    LayeredTarget &operator=(const LayeredTarget &) = delete;

    DWORD *bits;
    int width, height;
    COLORREF behind;
    bool clearType;
};

} // namespace draw
