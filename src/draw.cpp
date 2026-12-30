#include "draw.h"

#include <algorithm>

#include "analytics.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <map>
#include <string>
#include <tuple>
#include <vector>

using namespace Gdiplus;

namespace draw {

namespace {
int g_themeMode = 0;
}

void SetThemeMode(int mode) { g_themeMode = mode; }

Theme CurrentTheme()
{
    DWORD light = 0, size = sizeof light;
    RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                 L"SystemUsesLightTheme", RRF_RT_REG_DWORD, nullptr, &light, &size);
    if (g_themeMode) light = g_themeMode == 1;
    // Violet of our own; green, amber, red and blue only ever mean a battery state.
    if (light)
        return {Color(255, 245, 243, 255), Color(255, 255, 255, 255), Color(255, 229, 223, 250),
                Color(255, 28, 22, 64),    Color(255, 101, 94, 140),  Color(255, 232, 227, 248),
                Color(255, 22, 163, 94),   Color(255, 204, 128, 0),   Color(255, 220, 53, 69),
                Color(255, 0, 120, 212),   Color(255, 237, 233, 253), Color(255, 109, 74, 255),
                Color(255, 184, 70, 224)};
    return {Color(255, 21, 18, 41),    Color(255, 32, 28, 58),    Color(255, 49, 43, 85),
            Color(255, 244, 242, 255), Color(255, 167, 160, 204), Color(255, 53, 47, 90),
            Color(255, 61, 214, 140),  Color(255, 245, 184, 61),  Color(255, 255, 107, 122),
            Color(255, 76, 166, 255),  Color(255, 45, 39, 80),    Color(255, 139, 108, 255),
            Color(255, 214, 107, 255)};
}

Color WithAlpha(const Color &c, BYTE a) { return Color(a, c.GetR(), c.GetG(), c.GetB()); }

Color LevelColor(const Theme &t, int p, bool charging)
{
    if (charging) return t.blue;
    if (p < 0) return t.sub;
    if (p <= 20) return t.red;
    if (p <= 40) return t.amber;
    return t.green;
}

const wchar_t *KindGlyph(const std::string &kind)
{
    if (kind == "mouse") return L"";
    if (kind == "headset" || kind == "headphones" || kind == "earbuds") return L"";
    if (kind == "keyboard") return L"";
    if (kind == "controller" || kind == "gamepad") return L"";
    if (kind == "speaker") return L"";
    return L"";
}

HBITMAP CreateBackBuffer(int width, int height)
{
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = width;
    bi.bmiHeader.biHeight = -height;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    void *bits = nullptr;
    return CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
}

void RoundRectPath(GraphicsPath &p, const RectF &r, float rad)
{
    float d = rad * 2;
    p.AddArc(r.X, r.Y, d, d, 180, 90);
    p.AddArc(r.X + r.Width - d, r.Y, d, d, 270, 90);
    p.AddArc(r.X + r.Width - d, r.Y + r.Height - d, d, d, 0, 90);
    p.AddArc(r.X, r.Y + r.Height - d, d, d, 90, 90);
    p.CloseFigure();
}

void FillRound(Graphics &g, const RectF &r, float rad, const Color &c)
{
    GraphicsPath p;
    RoundRectPath(p, r, std::min(rad, std::min(r.Width, r.Height) / 2));
    SolidBrush b(c);
    g.FillPath(&b, &p);
}

namespace {

const LayeredTarget *g_layer = nullptr;

// The GDI font for a GDI+ font made in pixels. "Segoe UI Semibold" becomes Segoe UI at semibold weight.
HFONT MakeFont(const Font &f)
{
    LOGFONTW lf{};
    FontFamily family;
    f.GetFamily(&family);
    WCHAR name[LF_FACESIZE] = L"Segoe UI";
    family.GetFamilyName(name);
    lf.lfWeight = FW_NORMAL;
    if (wcscmp(name, L"Segoe UI Semibold") == 0)
    {
        wcscpy(name, L"Segoe UI");
        lf.lfWeight = FW_SEMIBOLD;
    }
    if (f.GetStyle() & FontStyleBold) lf.lfWeight = FW_BOLD;
    wcsncpy(lf.lfFaceName, name, LF_FACESIZE - 1);
    lf.lfHeight = -std::max(1L, std::lround(f.GetSize()));
    lf.lfCharSet = DEFAULT_CHARSET;
    // Text: the user's font smoothing setting (ClearType by default). Icons: grayscale, as Windows draws its own.
    lf.lfQuality = wcscmp(name, L"Segoe MDL2 Assets") == 0 ? ANTIALIASED_QUALITY : DEFAULT_QUALITY;
    return CreateFontIndirectW(&lf);
}

BYTE Ch(DWORD px, int shift) { return (BYTE)(px >> shift); }

// Fonts are made once and kept: making one for every string is what made drawing slow. There are only a few
// (face, size and weight), per screen scale.
HFONT CachedFont(const Font &f)
{
    static std::map<std::tuple<std::wstring, long, int>, HFONT> fonts;
    FontFamily family;
    f.GetFamily(&family);
    WCHAR name[LF_FACESIZE] = L"";
    family.GetFamilyName(name);
    HFONT &font = fonts[{name, std::lround(f.GetSize()), f.GetStyle()}];
    if (!font) font = MakeFont(f);
    return font;
}

// The work area for text that needs one. Kept between strings (drawing happens on the UI thread only).
struct Scratch
{
    HDC dc = nullptr;
    HBITMAP bmp = nullptr;
    DWORD *px = nullptr;
    int w = 0, h = 0;
    std::vector<DWORD> under; // the pixels before the text was drawn

    bool Fit(int width, int height)
    {
        if (!dc && !(dc = CreateCompatibleDC(nullptr))) return false;
        if (bmp && width <= w && height <= h) return true;
        const int nw = std::max(w, width), nh = std::max(h, height);
        BITMAPINFO bi{};
        bi.bmiHeader.biSize = sizeof bi.bmiHeader;
        bi.bmiHeader.biWidth = nw;
        bi.bmiHeader.biHeight = -nh;
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        void *raw = nullptr;
        HBITMAP made = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &raw, nullptr, 0);
        if (!made) return false;
        SelectObject(dc, made);
        if (bmp) DeleteObject(bmp);
        bmp = made;
        px = (DWORD *)raw;
        w = nw;
        h = nh;
        return true;
    }
};
Scratch g_scratch;

UINT TextFlags(StringAlignment h, StringAlignment v, bool ellipsis)
{
    UINT flags = DT_SINGLELINE | DT_NOPREFIX | DT_NOCLIP | (ellipsis ? DT_END_ELLIPSIS : 0);
    flags |= h == StringAlignmentCenter ? DT_CENTER : h == StringAlignmentFar ? DT_RIGHT : DT_LEFT;
    return flags | (v == StringAlignmentCenter ? DT_VCENTER : v == StringAlignmentFar ? DT_BOTTOM : DT_TOP);
}

} // namespace

LayeredTarget::LayeredTarget(void *b, int w, int h, COLORREF be, bool ct)
    : bits((DWORD *)b), width(w), height(h), behind(be), clearType(ct)
{
    g_layer = this;
}

LayeredTarget::~LayeredTarget()
{
    if (g_layer == this) g_layer = nullptr;
}

void Text(Graphics &g, const std::wstring &s, const Font &f, const Color &c, const RectF &r, StringAlignment h,
          StringAlignment v, bool ellipsis)
{
    if (s.empty() || c.GetA() == 0 || r.Width <= 0 || r.Height <= 0) return;
    Matrix m;
    g.GetTransform(&m);
    REAL e[6];
    m.GetElements(e);
    // The text's box in device pixels, and a work area around it with room for overhanging glyphs.
    const long L = std::lround(r.X + e[4]), T = std::lround(r.Y + e[5]);
    const long R = std::lround(r.X + r.Width + e[4]), B = std::lround(r.Y + r.Height + e[5]);
    const long pad = 2 + std::lround(f.GetSize() / 2);

    // Opaque text on an ordinary bitmap needs no work area: GDI draws it straight onto the target.
    if (!g_layer && c.GetA() == 255)
    {
        const HDC dc = g.GetHDC();
        const HGDIOBJ oldFont = SelectObject(dc, CachedFont(f));
        const int oldMode = SetBkMode(dc, TRANSPARENT);
        const COLORREF oldColor = SetTextColor(dc, RGB(c.GetR(), c.GetG(), c.GetB()));
        RECT box{L, T, R, B};
        DrawTextW(dc, s.c_str(), (int)s.size(), &box, TextFlags(h, v, ellipsis));
        SetTextColor(dc, oldColor);
        SetBkMode(dc, oldMode);
        SelectObject(dc, oldFont);
        g.ReleaseHDC(dc);
        return;
    }

    HDC target = nullptr;
    long W, H;
    if (g_layer)
    {
        g.Flush(FlushIntentionSync);
        W = g_layer->width;
        H = g_layer->height;
    }
    else
    {
        target = g.GetHDC();
        BITMAP bm{};
        if (GetObjectW(GetCurrentObject(target, OBJ_BITMAP), sizeof bm, &bm)) W = bm.bmWidth, H = bm.bmHeight;
        else W = H = 32767;
    }
    const long x0 = std::max(0L, L - pad), y0 = std::max(0L, T - pad);
    const long x1 = std::min(W, R + pad), y1 = std::min(H, B + pad);
    const int bw = (int)(x1 - x0), bh = (int)(y1 - y0);
    if (bw <= 0 || bh <= 0)
    {
        if (target) g.ReleaseHDC(target);
        return;
    }

    if (!g_scratch.Fit(bw, bh))
    {
        if (target) g.ReleaseHDC(target);
        return;
    }
    const HDC dc = g_scratch.dc;
    DWORD *px = g_scratch.px;
    const int stride = g_scratch.w;

    // What the text goes on: the target's pixels (in a layered buffer, over what shows through).
    const BYTE kr = GetRValue(g_layer ? g_layer->behind : 0), kg = GetGValue(g_layer ? g_layer->behind : 0),
               kb = GetBValue(g_layer ? g_layer->behind : 0);
    if (g_layer)
    {
        for (int y = 0; y < bh; ++y)
            for (int x = 0; x < bw; ++x)
            {
                DWORD d = g_layer->bits[(y0 + y) * W + x0 + x];
                int ia = 255 - Ch(d, 24);
                px[y * stride + x] = (DWORD)(Ch(d, 16) + kr * ia / 255) << 16 | (DWORD)(Ch(d, 8) + kg * ia / 255) << 8 |
                                 (DWORD)(Ch(d, 0) + kb * ia / 255);
            }
    }
    else
    {
        GdiFlush();
        BitBlt(dc, 0, 0, bw, bh, target, x0, y0, SRCCOPY);
    }
    GdiFlush();
    std::vector<DWORD> &under = g_scratch.under;
    under.resize((size_t)bw * bh);
    for (int y = 0; y < bh; ++y) memcpy(&under[(size_t)y * bw], px + (size_t)y * stride, (size_t)bw * 4);

    HGDIOBJ oldFont = SelectObject(dc, CachedFont(f));
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(c.GetR(), c.GetG(), c.GetB()));
    RECT box{L - x0, T - y0, R - x0, B - y0};
    DrawTextW(dc, s.c_str(), (int)s.size(), &box, TextFlags(h, v, ellipsis));
    GdiFlush();
    SelectObject(dc, oldFont);

    // A translucent color: mix the drawn text with what was under it.
    const int a = c.GetA();
    if (a < 255)
        for (int y = 0; y < bh; ++y)
            for (int x = 0; x < bw; ++x)
            {
                DWORD &p = px[y * stride + x];
                const DWORD u = under[y * bw + x];
                if (p == u) continue;
                auto mix = [&](int sh) { return (DWORD)((Ch(u, sh) * (255 - a) + Ch(p, sh) * a) / 255) << sh; };
                p = mix(16) | mix(8) | mix(0);
            }

    if (g_layer)
    {
        // Back into the layered buffer. Each pixel's opacity grows by how much the text covers it; what the
        // buffer let through, `behind`, is taken back out so that over `behind` the pixel looks as drawn.
        const int tc[3] = {c.GetR(), c.GetG(), c.GetB()}, kc[3] = {kr, kg, kb};
        for (int y = 0; y < bh; ++y)
            for (int x = 0; x < bw; ++x)
            {
                const DWORD p = px[y * stride + x] & 0xFFFFFF, u = under[y * bw + x] & 0xFFFFFF;
                if (p == u) continue;
                DWORD &d = g_layer->bits[(y0 + y) * W + x0 + x];
                const int da = Ch(d, 24);
                // How much the text covers each color channel (ClearType covers them unevenly).
                float cov[3], cover = 0, sum = 0;
                int counted = 0;
                for (int k = 0; k < 3; ++k)
                {
                    int sh = 16 - 8 * k, span = tc[k] - Ch(u, sh);
                    cov[k] = std::abs(span) >= 24 ? std::clamp((Ch(p, sh) - Ch(u, sh)) / (float)span, 0.0f, 1.0f) : -1;
                    if (cov[k] >= 0) cover = std::max(cover, cov[k]), sum += cov[k], ++counted;
                }
                int col[3];
                for (int k = 0; k < 3; ++k) col[k] = Ch(p, 16 - 8 * k);
                if (!g_layer->clearType && counted)
                {
                    // Grayscale: the channels' mean coverage, in the text color. Same weight as ClearType text,
                    // without color fringes.
                    cover = sum / counted;
                    for (int k = 0; k < 3; ++k)
                    {
                        int uc = Ch(u, 16 - 8 * k);
                        col[k] = (int)std::lround(uc + (tc[k] - uc) * cover);
                    }
                }
                const int A = std::min(255, (int)std::lround(da + (255 - da) * cover));
                DWORD out = (DWORD)A << 24;
                for (int k = 0; k < 3; ++k) out |= (DWORD)std::clamp(col[k] - kc[k] * (255 - A) / 255, 0, A) << (16 - 8 * k);
                d = out;
            }
    }
    else
    {
        BitBlt(target, x0, y0, bw, bh, dc, 0, 0, SRCCOPY);
        g.ReleaseHDC(target);
    }
}

float TextWidth(Graphics &, const std::wstring &s, const Font &f)
{
    HDC dc = CreateCompatibleDC(nullptr);
    HGDIOBJ old = SelectObject(dc, CachedFont(f));
    SIZE size{};
    GetTextExtentPoint32W(dc, s.c_str(), (int)s.size(), &size);
    SelectObject(dc, old);
    DeleteDC(dc);
    return (float)size.cx;
}

void Ring(Graphics &g, const Theme &t, const RectF &box, float stroke, int percent, const Color &c, float sweep)
{
    RectF r(box.X + stroke / 2, box.Y + stroke / 2, box.Width - stroke, box.Height - stroke);
    Pen track(t.track, stroke);
    g.DrawEllipse(&track, r);
    const float angle = 360.0f * std::min(percent, 100) / 100.0f * sweep;
    if (percent <= 0 || angle <= 0) return;
    Pen arc(c, stroke);
    arc.SetStartCap(LineCapRound);
    arc.SetEndCap(LineCapRound);
    g.DrawArc(&arc, r, -90, angle);
}

bool HourBars(Graphics &g, const Theme &t, const std::vector<Sample> &spark, bool connected, int64_t now, int hours,
              const RectF &area, float gap, const Color &c, float grow)
{
    const int64_t from = now - hours * 3600LL;
    std::vector<int> level(hours, -1);
    std::vector<bool> charged(hours, false);
    const Sample *prev = nullptr;
    auto hold = [&](int64_t a, int64_t b, const Sample &s) { // `s` was true from a to b
        a = std::max(a, from);
        b = std::min(b, now - 1);
        if (a > b) return;
        for (int64_t h = (a - from) / 3600; h <= (b - from) / 3600; ++h)
        {
            level[(size_t)h] = s.percent;
            if (s.charging) charged[(size_t)h] = true;
        }
    };
    for (const Sample &s : spark)
    {
        if (prev && s.t - prev->t <= analytics::kGapMaxSec) hold(prev->t, s.t, *prev);
        if (s.percent < 0 || !s.connected)
        {
            prev = nullptr;
            continue;
        }
        hold(s.t, s.t, s);
        prev = &s;
    }
    if (prev && connected && now - prev->t <= analytics::kGapMaxSec) hold(prev->t, now, *prev);

    const float slot = area.Width / hours, bw = std::max(2.0f, slot - gap);
    const float radius = std::min(bw / 2, gap), stub = std::min(3.0f, bw / 2) + 0.5f;
    const float base = area.Y + area.Height;
    bool any = false;
    for (int h = 0; h < hours; ++h)
    {
        const float x = area.X + h * slot + (slot - bw) / 2;
        if (level[h] < 0)
        {
            FillRound(g, RectF(x, base - stub, bw, stub), stub / 2, WithAlpha(t.text, 22));
            continue;
        }
        any = true;
        const float bh = std::max(stub * 1.5f, area.Height * level[h] / 100.0f * grow);
        FillRound(g, RectF(x, area.Y, bw, area.Height), radius, WithAlpha(t.text, 10)); // the empty part
        FillRound(g, RectF(x, base - bh, bw, bh), std::min(radius, bh / 2),
                  WithAlpha(charged[h] ? t.blue : c, h == hours - 1 ? 255 : 165));
    }
    return any;
}

} // namespace draw
