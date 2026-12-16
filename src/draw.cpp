#include "draw.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cwchar>
#include <vector>

using namespace Gdiplus;

namespace draw {

Theme CurrentTheme()
{
    DWORD light = 0, size = sizeof light;
    RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                 L"SystemUsesLightTheme", RRF_RT_REG_DWORD, nullptr, &light, &size);
    if (light)
        return {Color(255, 243, 244, 246), Color(255, 255, 255, 255), Color(255, 222, 225, 230),
                Color(255, 21, 23, 26),    Color(255, 95, 102, 112),  Color(255, 227, 230, 234),
                Color(255, 22, 163, 94),   Color(255, 204, 128, 0),   Color(255, 220, 53, 53),
                Color(255, 0, 120, 212),   Color(255, 228, 231, 236)};
    return {Color(255, 30, 31, 34),   Color(255, 42, 44, 49),    Color(255, 56, 59, 65),
            Color(255, 242, 243, 245), Color(255, 160, 164, 171), Color(255, 60, 63, 69),
            Color(255, 61, 214, 140),  Color(255, 245, 184, 61),  Color(255, 242, 95, 92),
            Color(255, 76, 166, 255),  Color(255, 58, 61, 67)};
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

    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = bw;
    bi.bmiHeader.biHeight = -bh;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    void *raw = nullptr;
    HDC dc = CreateCompatibleDC(target);
    HBITMAP dib = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &raw, nullptr, 0);
    if (!dib)
    {
        DeleteDC(dc);
        if (target) g.ReleaseHDC(target);
        return;
    }
    HGDIOBJ oldBmp = SelectObject(dc, dib);
    DWORD *px = (DWORD *)raw;
    const size_t n = (size_t)bw * bh;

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
                px[y * bw + x] = (DWORD)(Ch(d, 16) + kr * ia / 255) << 16 | (DWORD)(Ch(d, 8) + kg * ia / 255) << 8 |
                                 (DWORD)(Ch(d, 0) + kb * ia / 255);
            }
    }
    else
    {
        GdiFlush();
        BitBlt(dc, 0, 0, bw, bh, target, x0, y0, SRCCOPY);
    }
    GdiFlush();
    std::vector<DWORD> under(px, px + n);

    HFONT font = MakeFont(f);
    HGDIOBJ oldFont = SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(c.GetR(), c.GetG(), c.GetB()));
    UINT flags = DT_SINGLELINE | DT_NOPREFIX | DT_NOCLIP | (ellipsis ? DT_END_ELLIPSIS : 0);
    flags |= h == StringAlignmentCenter ? DT_CENTER : h == StringAlignmentFar ? DT_RIGHT : DT_LEFT;
    flags |= v == StringAlignmentCenter ? DT_VCENTER : v == StringAlignmentFar ? DT_BOTTOM : DT_TOP;
    RECT box{L - x0, T - y0, R - x0, B - y0};
    DrawTextW(dc, s.c_str(), (int)s.size(), &box, flags);
    GdiFlush();
    SelectObject(dc, oldFont);
    DeleteObject(font);

    // A translucent color: mix the drawn text with what was under it.
    const int a = c.GetA();
    if (a < 255)
        for (size_t i = 0; i < n; ++i)
        {
            DWORD p = px[i], u = under[i];
            if (p == u) continue;
            auto mix = [&](int sh) { return (DWORD)((Ch(u, sh) * (255 - a) + Ch(p, sh) * a) / 255) << sh; };
            px[i] = mix(16) | mix(8) | mix(0);
        }

    if (g_layer)
    {
        // Back into the layered buffer. Each pixel's opacity grows by how much the text covers it; what the
        // buffer let through, `behind`, is taken back out so that over `behind` the pixel looks as drawn.
        const int tc[3] = {c.GetR(), c.GetG(), c.GetB()}, kc[3] = {kr, kg, kb};
        for (int y = 0; y < bh; ++y)
            for (int x = 0; x < bw; ++x)
            {
                const DWORD p = px[y * bw + x] & 0xFFFFFF, u = under[y * bw + x] & 0xFFFFFF;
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
    SelectObject(dc, oldBmp);
    DeleteObject(dib);
    DeleteDC(dc);
}

float TextWidth(Graphics &, const std::wstring &s, const Font &f)
{
    HDC dc = CreateCompatibleDC(nullptr);
    HFONT font = MakeFont(f);
    HGDIOBJ old = SelectObject(dc, font);
    SIZE size{};
    GetTextExtentPoint32W(dc, s.c_str(), (int)s.size(), &size);
    SelectObject(dc, old);
    DeleteObject(font);
    DeleteDC(dc);
    return (float)size.cx;
}

} // namespace draw
