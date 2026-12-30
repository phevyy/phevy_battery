#include "widget.h"

#include <algorithm>
#include <cmath>

#include "draw.h"
#include "text.h"

using namespace Gdiplus;

namespace widget {

namespace {

const wchar_t *Glyph(const std::string &kind)
{
    if (kind == "mouse") return L"";
    if (kind == "headset" || kind == "headphones" || kind == "earbuds") return L"";
    if (kind == "keyboard") return L"";
    if (kind == "controller" || kind == "gamepad") return L"";
    if (kind == "speaker") return L"";
    return L"";
}

std::wstring Label(const Item &it) { return it.percent >= 0 ? FormatPercent(it.percent) : L"?"; }

// Item geometry in DIPs.
constexpr float kPad = 5, kIcon = 16, kGap = 5, kBolt = 13, kSpacing = 2;
constexpr float kRingIcon = 14, kRingGap = 4, kRing = 26;
constexpr float kBattW = 22, kBattH = 12, kBattNub = 3;

struct Palette
{
    Color fg, track, red, amber, blue, badgeBg;
};

Palette MakePalette(bool light)
{
    return {light ? Color(255, 20, 20, 20) : Color(255, 255, 255, 255),
            light ? Color(70, 0, 0, 0) : Color(80, 255, 255, 255),
            light ? Color(255, 212, 40, 40) : Color(255, 242, 80, 76),
            light ? Color(255, 196, 120, 0) : Color(255, 245, 184, 61),
            light ? Color(255, 0, 103, 192) : Color(255, 76, 166, 255),
            light ? Color(255, 238, 238, 238) : Color(255, 36, 36, 36)};
}

Color Alpha(const Color &c, BYTE a) { return Color((BYTE)(c.GetA() * a / 255), c.GetR(), c.GetG(), c.GetB()); }

bool IsLow(const Item &it) { return it.percent >= 0 && it.percent <= 20 && !it.charging; }
bool IsMid(const Item &it) { return it.percent > 20 && it.percent <= 40 && !it.charging; }

// Color of the level (bar, ring, battery fill): blue charging, red low, amber getting low, else the text color.
Color LevelColor(const Item &it, const Palette &p)
{
    if (it.charging) return p.blue;
    if (IsLow(it)) return p.red;
    if (IsMid(it)) return p.amber;
    return p.fg;
}

float TextWidth(Graphics &g, const std::wstring &s, const Font &f) { return std::ceil(draw::TextWidth(g, s, f)); }

// Centered both ways in r.
void Centered(Graphics &g, const wchar_t *s, const Font &f, const Color &c, const RectF &r)
{
    draw::Text(g, s, f, c, r, StringAlignmentCenter, StringAlignmentCenter, false);
}

void RoundRect(GraphicsPath &p, const RectF &r, float rad)
{
    float d = rad * 2;
    p.AddArc(r.X, r.Y, d, d, 180, 90);
    p.AddArc(r.X + r.Width - d, r.Y, d, d, 270, 90);
    p.AddArc(r.X + r.Width - d, r.Y + r.Height - d, d, d, 0, 90);
    p.AddArc(r.X, r.Y + r.Height - d, d, d, 90, 90);
    p.CloseFigure();
}

} // namespace

Conn ConnFromVia(const std::string &via)
{
    std::string v = via;
    std::transform(v.begin(), v.end(), v.begin(), [](unsigned char c) { return (char)tolower(c); });
    if (v.find("bluetooth") != std::string::npos) return Conn::Bluetooth;
    if (v.find("receiver") != std::string::npos || v.find("dongle") != std::string::npos ||
        v.find("2.4") != std::string::npos || v.find("usb") != std::string::npos ||
        v.find("cable") != std::string::npos)
        return Conn::Receiver;
    return Conn::Unknown;
}

bool LightTaskbar()
{
    DWORD light = 0, size = sizeof light;
    RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                 L"SystemUsesLightTheme", RRF_RT_REG_DWORD, nullptr, &light, &size);
    return light != 0;
}

Layout Measure(const std::vector<Item> &items, const Look &look)
{
    const float s = look.scale;
    Layout l;
    Bitmap tmp(1, 1, PixelFormat32bppPARGB);
    Graphics g(&tmp);
    FontFamily ui(L"Segoe UI");
    Font font(&ui, 12 * s, FontStyleRegular, UnitPixel);
    float x = 0;
    for (size_t i = 0; i < items.size(); ++i)
    {
        const Item &it = items[i];
        if (i) x += kSpacing * s;
        float start = x, w;
        if (it.off) // pinned and away: the crossed-out icon alone
        {
            x += (kPad + kIcon + kPad) * s;
            l.spans.push_back({start, x});
            continue;
        }
        switch (look.style)
        {
        case Style::Ring: w = kPad + kRingIcon + kRingGap + kRing + kPad; break;
        case Style::Battery: w = kPad + kIcon + kGap + kBattW + kBattNub + kPad; break;
        default: w = kPad + kIcon + kGap + kPad + (it.charging ? kBolt : 0); break;
        }
        x += w * s;
        if (look.style == Style::Classic || look.style == Style::Compact) x += TextWidth(g, Label(it), font);
        l.spans.push_back({start, x});
    }
    l.width = (int)std::ceil(x);
    return l;
}

void Draw(Graphics &g, const std::vector<Item> &items, const Look &look, const Layout &layout, float H, int hover)
{
    const float s = look.scale;
    auto S = [s](float v) { return v * s; };
    const Palette p = MakePalette(look.light);
    g.SetSmoothingMode(SmoothingModeAntiAlias);

    if (hover >= 0 && hover < (int)layout.spans.size())
    {
        const auto &sp = layout.spans[hover];
        GraphicsPath path;
        RoundRect(path, RectF(sp.first, S(3), sp.second - sp.first, H - S(6)), S(3));
        SolidBrush wash(look.light ? Color(28, 0, 0, 0) : Color(26, 255, 255, 255));
        g.FillPath(&wash, &path);
    }

    FontFamily ui(L"Segoe UI"), semi(L"Segoe UI Semibold"), icons(L"Segoe MDL2 Assets");
    Font font(&ui, S(12), FontStyleRegular, UnitPixel);
    Font glyph(&icons, S(16), FontStyleRegular, UnitPixel);
    Font smallGlyph(&icons, S(kRingIcon), FontStyleRegular, UnitPixel);
    Font bolt(&icons, S(10), FontStyleRegular, UnitPixel);
    Font ringNum(&semi, S(9.5f), FontStyleRegular, UnitPixel);
    Font badgeGlyph(&icons, S(7), FontStyleRegular, UnitPixel);

    const float cy = H / 2;
    for (size_t i = 0; i < items.size() && i < layout.spans.size(); ++i)
    {
        const Item &it = items[i];
        const BYTE a = it.off ? 140 : it.asleep ? 130 : 255;
        const Color fg = Alpha(p.fg, a), level = Alpha(LevelColor(it, p), a);
        float x = layout.spans[i].first + S(kPad);

        // Device icon (smaller next to a ring).
        float iconW = look.style == Style::Ring ? S(kRingIcon) : S(kIcon);
        Centered(g, Glyph(it.kind), look.style == Style::Ring ? smallGlyph : glyph, fg,
                 RectF(x, cy - S(10), iconW, S(20)));
        if (look.badge && it.conn != Conn::Unknown)
        {
            // A small disc on the icon's lower right corner, cut out of the icon by the taskbar color.
            float bx = x + iconW - S(2), by = cy + S(5.5f), r = S(4.6f);
            SolidBrush bg(p.badgeBg);
            g.FillEllipse(&bg, bx - r, by - r, 2 * r, 2 * r);
            Centered(g, it.conn == Conn::Bluetooth ? L"\uE702" : L"\uE88E", badgeGlyph, fg,
                     RectF(bx - r, by - r, 2 * r, 2 * r));
        }
        x += iconW;
        if (it.off)
        {
            const float left = x - iconW + S(1), right = x - S(1), top = cy - S(8), bottom = cy + S(8);
            // A wider stroke in the taskbar's color first, so the line stands apart from the icon.
            Pen gap(look.light ? Color(255, 238, 238, 238) : Color(255, 31, 31, 31), S(3.6f));
            g.DrawLine(&gap, left, top, right, bottom);
            Pen slash(Alpha(p.fg, 190), S(1.4f));
            slash.SetStartCap(LineCapRound);
            slash.SetEndCap(LineCapRound);
            g.DrawLine(&slash, left, top, right, bottom);
            continue;
        }

        switch (look.style)
        {
        case Style::Classic:
        case Style::Compact:
        {
            x += S(kGap);
            std::wstring label = Label(it);
            float tw = TextWidth(g, label, font);
            bool classic = look.style == Style::Classic;
            // Classic: the bar carries the color, the number turns red only when low.
            // Compact: no bar, so the number itself carries the level color (except while charging).
            Color textColor = IsLow(it) || (!classic && IsMid(it)) ? level : fg;
            float ty = classic ? cy - S(11) : cy - S(8);
            draw::Text(g, label, font, textColor, RectF(x, ty, tw + S(2), S(16)), StringAlignmentNear,
                       StringAlignmentCenter, false);
            if (classic)
            {
                float barY = cy + S(6), bh = std::max(2.0f, S(2));
                SolidBrush track(p.track);
                g.FillRectangle(&track, x, barY, tw, bh);
                if (it.percent > 0)
                {
                    SolidBrush fill(level);
                    g.FillRectangle(&fill, x, barY, std::max(bh, tw * it.percent / 100.0f), bh);
                }
            }
            x += tw;
            if (it.charging)
            {
                Centered(g, L"\uE945", bolt, Alpha(p.blue, a),
                         RectF(x + S(3), cy - S(classic ? 9 : 6), S(kBolt - 3), S(12)));
            }
            break;
        }
        case Style::Ring:
        {
            x += S(kRingGap);
            float d = S(kRing) - S(4), stroke = std::max(2.0f, S(2.6f));
            RectF ring(x + S(2), cy - d / 2, d, d);
            Pen track(p.track, stroke);
            g.DrawEllipse(&track, ring);
            if (it.percent > 0)
            {
                Pen arc(level, stroke);
                arc.SetStartCap(LineCapRound);
                arc.SetEndCap(LineCapRound);
                g.DrawArc(&arc, ring, -90, 360.0f * std::min(it.percent, 100) / 100.0f);
            }
            std::wstring n = it.percent >= 0 ? std::to_wstring(it.percent) : L"?";
            Centered(g, n.c_str(), ringNum, fg, ring);
            break;
        }
        case Style::Battery:
        {
            x += S(kGap);
            RectF body(x, cy - S(kBattH) / 2, S(kBattW), S(kBattH));
            GraphicsPath outline;
            RoundRect(outline, body, S(3));
            Pen pen(Alpha(fg, 210), std::max(1.0f, S(1.3f)));
            g.DrawPath(&pen, &outline);
            SolidBrush nub(Alpha(fg, 210));
            g.FillRectangle(&nub, body.X + body.Width + S(1), cy - S(2.5f), S(kBattNub - 1), S(5));
            if (it.percent > 0)
            {
                float inset = S(2.2f);
                RectF fill(body.X + inset, body.Y + inset,
                           std::max(S(1.5f), (body.Width - 2 * inset) * std::min(it.percent, 100) / 100.0f),
                           body.Height - 2 * inset);
                GraphicsPath fp;
                RoundRect(fp, fill, S(1.2f));
                SolidBrush fb(level);
                g.FillPath(&fb, &fp);
            }
            if (it.charging)
            {
                Font b(&icons, S(8.5f), FontStyleRegular, UnitPixel);
                Centered(g, L"\uE945", b, fg, body);
            }
            break;
        }
        }
    }
}

} // namespace widget
