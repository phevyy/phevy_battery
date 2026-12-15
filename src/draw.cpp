#include "draw.h"

#include <algorithm>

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

void Text(Graphics &g, const std::wstring &s, const Font &f, const Color &c, const RectF &r, StringAlignment h,
          StringAlignment v)
{
    StringFormat fmt(StringFormat::GenericTypographic());
    fmt.SetAlignment(h);
    fmt.SetLineAlignment(v);
    fmt.SetTrimming(StringTrimmingEllipsisCharacter);
    fmt.SetFormatFlags(StringFormatFlagsNoWrap | StringFormatFlagsMeasureTrailingSpaces);
    SolidBrush b(c);
    g.DrawString(s.c_str(), -1, &f, r, &fmt, &b);
}

float TextWidth(Graphics &g, const std::wstring &s, const Font &f)
{
    RectF out;
    StringFormat fmt(StringFormat::GenericTypographic());
    fmt.SetFormatFlags(StringFormatFlagsNoWrap | StringFormatFlagsMeasureTrailingSpaces);
    g.MeasureString(s.c_str(), -1, &f, PointF(0, 0), &fmt, &out);
    return out.Width;
}

} // namespace draw
