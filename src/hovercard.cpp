#include "hovercard.h"

#include <gdiplus.h>
#include <shellscalingapi.h>

#include <algorithm>
#include <cmath>
#include <vector>

#include "draw.h"
#include "log.h"
#include "text.h"

using namespace Gdiplus;
using namespace draw;

namespace hovercard {

namespace {

const wchar_t kClass[] = L"PhevyBatteryHoverCard";
constexpr UINT_PTR kTimerDelay = 1, kTimerFade = 2;
constexpr UINT kDelayMs = 350;
constexpr int kFadeSteps = 11;   // x 15 ms
constexpr float kRise = 8;       // DIPs the card floats up (or down) while fading in

// Layout in DIPs.
constexpr float kShadow = 14; // transparent margin around the card for the shadow
constexpr float kCardW = 320, kPad = 16;
constexpr float kChartTop = 250, kChartH = 56, kCardH = 340;

HINSTANCE g_inst = nullptr;
HWND g_wnd = nullptr;
panel::Row g_row;
int64_t g_now = 0;
RECT g_anchor{};
std::string g_key;   // device on the card (or pending)
bool g_shown = false; // visible (or fading in)
int g_fade = 0;
float g_scale = 1;

// The rendered card, kept for the fade-in steps.
HDC g_mem = nullptr;
HBITMAP g_dib = nullptr;
HGDIOBJ g_oldBmp = nullptr;
SIZE g_size{};
POINT g_pos{};
bool g_above = true; // the card sits above its anchor (taskbar at the bottom)

float S(float v) { return v * g_scale; }

void FreeSurface()
{
    if (g_mem)
    {
        SelectObject(g_mem, g_oldBmp);
        DeleteObject(g_dib);
        DeleteDC(g_mem);
    }
    g_mem = nullptr;
    g_dib = nullptr;
}

std::wstring StatusChip(const panel::Row &r, Color &c, const Theme &t)
{
    const auto &in = r.insight;
    int p = in.percent;
    if (!r.info.connected) { c = t.sub; return tx(L"Bağlı değil", L"Not connected"); }
    if (in.charging) { c = t.blue; return p >= 100 ? tx(L"Doldu", L"Full") : tx(L"Şarj oluyor", L"Charging"); }
    if (r.info.asleep) { c = t.sub; return tx(L"Uykuda", L"Asleep"); }
    if (p < 0) { c = t.sub; return tx(L"Bilinmiyor", L"Unknown"); }
    if (p <= 20) { c = t.red; return tx(L"Düşük pil", L"Low battery"); }
    if (p <= 40) { c = t.amber; return tx(L"Orta", L"Medium"); }
    c = t.green;
    return tx(L"İyi durumda", L"Good");
}

void Tile(Graphics &g, const Theme &t, const Fonts &f, const RectF &r, const wchar_t *icon,
          const std::wstring &label, const std::wstring &value, const Color &valueColor)
{
    FillRound(g, r, S(10), WithAlpha(t.text, 11));
    Font glyph(&f.icons, S(13), FontStyleRegular, UnitPixel);
    Text(g, icon, glyph, valueColor, RectF(r.X + S(10), r.Y, S(18), r.Height), StringAlignmentCenter,
         StringAlignmentCenter, false);
    Font lf(&f.ui, S(10.5f), FontStyleRegular, UnitPixel);
    Text(g, label, lf, t.sub, RectF(r.X + S(36), r.Y + S(6), r.Width - S(40), S(14)));
    Font vf(&f.semi, S(13.5f), FontStyleRegular, UnitPixel);
    Text(g, value, vf, valueColor, RectF(r.X + S(36), r.Y + S(21), r.Width - S(40), S(18)));
}

void DrawChart(Graphics &g, const Theme &t, const Fonts &f, const RectF &area, Color lc)
{
    Font small(&f.ui, S(10.5f), FontStyleRegular, UnitPixel);
    if (!HourBars(g, t, g_row.spark, g_row.info.connected, g_now, 24, area, S(3.5f), lc))
        Text(g, tx(L"Son 24 saatte veri yok", L"No data in the last 24 hours"), small, t.sub, area,
             StringAlignmentCenter, StringAlignmentCenter);

    // Time axis.
    const float ty = area.Y + area.Height + S(5);
    Text(g, tx(L"24 sa önce", L"24 h ago"), small, t.sub, RectF(area.X, ty, S(90), S(14)));
    Text(g, tx(L"12 sa", L"12 h"), small, t.sub, RectF(area.X + area.Width / 2 - S(30), ty, S(60), S(14)),
         StringAlignmentCenter);
    Text(g, tx(L"Şimdi", L"Now"), small, t.sub, RectF(area.X + area.Width - S(60), ty, S(60), S(14)),
         StringAlignmentFar);
}

void Render()
{
    const int W = (int)std::ceil(S(kCardW + 2 * kShadow)), H = (int)std::ceil(S(kCardH + 2 * kShadow));
    FreeSurface();
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = W;
    bi.bmiHeader.biHeight = -H;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    void *bits = nullptr;
    HDC screen = GetDC(nullptr);
    g_mem = CreateCompatibleDC(screen);
    g_dib = CreateDIBSection(screen, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    ReleaseDC(nullptr, screen);
    if (!g_dib)
    {
        DeleteDC(g_mem);
        g_mem = nullptr;
        return;
    }
    g_oldBmp = SelectObject(g_mem, g_dib);
    g_size = SIZE{W, H};

    Bitmap canvas(W, H, W * 4, PixelFormat32bppPARGB, (BYTE *)bits);
    Graphics g(&canvas);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(PixelOffsetModeHalf);
    g.Clear(Color(0, 0, 0, 0));

    Theme t = CurrentTheme();
    // Text sits on the opaque card.
    LayeredTarget text(bits, W, H, RGB(t.card.GetR(), t.card.GetG(), t.card.GetB()), true);
    Fonts f;
    const auto &r = g_row;
    const auto &in = r.insight;
    int p = in.percent >= 0 ? in.percent : r.info.percent;
    Color lc = LevelColor(t, p, in.charging && r.info.connected);
    if (!r.info.connected) lc = t.sub;
    // The chart shows the level in its own color; charging stretches are blue on top of it.
    Color chartColor = r.info.connected ? LevelColor(t, p, false) : t.sub;

    // Soft shadow: stacked translucent rounded rects, slightly lower than the card.
    RectF card(S(kShadow), S(kShadow), S(kCardW), S(kCardH));
    for (int i = 10; i >= 1; --i)
    {
        float grow = S(i * 1.2f);
        RectF sr(card.X - grow, card.Y - grow + S(3), card.Width + 2 * grow, card.Height + 2 * grow);
        FillRound(g, sr, S(14) + grow, Color((BYTE)(i == 1 ? 30 : 6), 0, 0, 0));
    }
    FillRound(g, card, S(14), t.card);
    {
        GraphicsPath border;
        RoundRectPath(border, card, S(14));
        Pen pen(t.border, 1);
        g.DrawPath(&pen, &border);
    }
    const float x0 = card.X + S(kPad), w = card.Width - S(2 * kPad);
    auto Y = [&](float dip) { return card.Y + S(dip); };

    // A soft glow in the level's color behind the gauge.
    {
        GraphicsPath clip;
        RoundRectPath(clip, card, S(14));
        g.SetClip(&clip);
        GraphicsPath glow;
        RectF area(card.X - S(70), card.Y - S(90), S(220), S(220));
        glow.AddEllipse(area);
        PathGradientBrush pg(&glow);
        pg.SetCenterColor(WithAlpha(lc, 40));
        Color edge = WithAlpha(lc, 0);
        INT count = 1;
        pg.SetSurroundColors(&edge, &count);
        g.FillPath(&pg, &glow);
        g.ResetClip();
    }

    // Header: a ring gauge with the level in it; name, connection and status beside it.
    const float d = S(68);
    Ring(g, t, RectF(x0, Y(16), d, d), S(6), p, lc);
    Font big(&f.semi, S(p >= 100 ? 18.0f : 21.0f), FontStyleRegular, UnitPixel);
    Text(g, p >= 0 ? panel::PercentText(p) : L"—", big, t.text, RectF(x0, Y(16), d, d), StringAlignmentCenter,
         StringAlignmentCenter, false);

    const float nx = x0 + d + S(14), nw = w - d - S(14);
    Font name(&f.semi, S(15), FontStyleRegular, UnitPixel);
    Font sub(&f.ui, S(12), FontStyleRegular, UnitPixel);
    Text(g, Widen(r.info.name), name, t.text, RectF(nx, Y(18), nw, S(20)));
    Font glyph(&f.icons, S(12), FontStyleRegular, UnitPixel);
    Text(g, KindGlyph(r.info.kind), glyph, t.sub, RectF(nx, Y(40), S(14), S(17)), StringAlignmentNear,
         StringAlignmentCenter, false);
    Text(g, ViaText(r.info.via), sub, t.sub, RectF(nx + S(19), Y(40), nw - S(19), S(17)));
    Color chipColor;
    std::wstring chip = StatusChip(r, chipColor, t);
    Font chipFont(&f.semi, S(11), FontStyleRegular, UnitPixel);
    RectF chipRect(nx, Y(62), TextWidth(g, chip, chipFont) + S(28), S(20));
    FillRound(g, chipRect, S(10), WithAlpha(chipColor, 36));
    SolidBrush dot(chipColor);
    g.FillEllipse(&dot, chipRect.X + S(9), chipRect.Y + S(7), S(6), S(6));
    Text(g, chip, chipFont, chipColor, RectF(chipRect.X + S(19), chipRect.Y, chipRect.Width - S(19), chipRect.Height),
         StringAlignmentNear, StringAlignmentCenter, false);

    // The one thing to know, full width so a long range is never cut off.
    std::wstring title = tx(L"Kalan süre", L"Time remaining"), value = tx(L"Öğreniyor", L"Learning"), note;
    Color valueColor = t.sub;
    const bool charging = in.charging && r.info.connected;
    if (!r.info.connected)
    {
        title = tx(L"Son görülme", L"Last seen");
        value = FormatAgo(g_now - r.lastSeen);
    }
    else if (charging)
    {
        title = tx(L"Dolmasına", L"Full in");
        if (in.percent >= 100) value = tx(L"Doldu", L"Full"), valueColor = t.blue;
        else if (in.toFullHours > 0) value = L"≈ " + FormatHours(in.toFullHours), valueColor = t.text;
    }
    else if (in.remainingHours > 0)
    {
        value = FormatHoursRange(in.remainingHoursLo, in.remainingHoursHi);
        valueColor = t.text;
        if (in.emptyAt > 0 && in.emptyAtLo > 0 && in.emptyAtHi > 0)
            note = tx(L"Biter: ", L"Runs out: ") + FormatWhenRange(in.emptyAtLo, in.emptyAtHi, g_now);
        else if (in.emptyAt > 0)
            note = tx(L"Biter: ", L"Runs out: ") + FormatWhen(in.emptyAt, g_now);
        else if (in.remainingDays > 0)
            note = tx(L"Bu tempoyla ≈ ", L"At this pace ≈ ") + FormatDays(in.remainingDays) + tx(L" yeter", L"");
    }
    else
        note = tx(L"Tahminler kullandıkça netleşir", L"Predictions improve as you use it");

    RectF hero(x0, Y(96), w, S(70));
    FillRound(g, hero, S(10), WithAlpha(t.text, 11));
    Font lf(&f.ui, S(11), FontStyleRegular, UnitPixel);
    Text(g, title, lf, t.sub, RectF(x0 + S(12), Y(103), w - S(24), S(15)));
    Font hv(&f.semi, S(19), FontStyleRegular, UnitPixel);
    Text(g, value, hv, valueColor, RectF(x0 + S(12), Y(119), w - S(24), S(25)));
    Font nf(&f.ui, S(11), FontStyleRegular, UnitPixel);
    Text(g, note, nf, t.sub, RectF(x0 + S(12), Y(145), w - S(24), S(15)));

    // Two tiles: health and full charge.
    const float tw = (w - S(8)) / 2;
    std::wstring health;
    Color healthColor = t.sub;
    if (in.healthPct >= 0)
    {
        health = panel::PercentText(in.healthPct);
        healthColor = in.healthPct >= 80 ? t.green : in.healthPct >= 60 ? t.amber : t.red;
    }
    else
        health = std::to_wstring(in.healthSegments) + L"/" + std::to_wstring(analytics::kHealthMinSegments) +
                 tx(L" şarj", L" charges");
    Tile(g, t, f, RectF(x0, Y(174), tw, S(44)), L"\uEB51", tx(L"Pil sağlığı", L"Battery health"), health, healthColor);
    Tile(g, t, f, RectF(x0 + tw + S(8), Y(174), tw, S(44)), L"\uE945", tx(L"Tam şarj", L"Full charge"),
         in.fullChargeHours > 0 ? L"≈ " + FormatHours(in.fullChargeHours) : std::wstring(L"—"),
         in.fullChargeHours > 0 ? t.text : t.sub);

    // Chart.
    Font section(&f.semi, S(12), FontStyleRegular, UnitPixel);
    Text(g, tx(L"Son 24 saat", L"Last 24 hours"), section, t.sub, RectF(x0, Y(228), w / 2, S(16)));
    if (in.cycles >= 0.1)
        Text(g, FormatDecimal(in.cycles, 1) + tx(L" şarj döngüsü", L" charge cycles"), nf, t.sub,
             RectF(x0 + w / 2, Y(229), w / 2, S(15)), StringAlignmentFar);
    DrawChart(g, t, f, RectF(x0, Y(kChartTop), w, S(kChartH)), chartColor);
}

void Present(BYTE alpha)
{
    if (!g_mem) return;
    POINT src{0, 0};
    BLENDFUNCTION blend{AC_SRC_OVER, 0, alpha, AC_SRC_ALPHA};
    // Floats into place from the taskbar side as it fades in.
    POINT at = g_pos;
    at.y += (LONG)std::lround((g_above ? 1 : -1) * S(kRise) * (1 - alpha / 255.0f));
    UpdateLayeredWindow(g_wnd, nullptr, &at, &g_size, g_mem, &src, 0, &blend, ULW_ALPHA);
}

void ComputePosition()
{
    POINT c{(g_anchor.left + g_anchor.right) / 2, (g_anchor.top + g_anchor.bottom) / 2};
    HMONITOR mon = MonitorFromPoint(c, MONITOR_DEFAULTTONEAREST);
    UINT dx = 96, dy = 96;
    if (FAILED(GetDpiForMonitor(mon, MDT_EFFECTIVE_DPI, &dx, &dy))) dx = 96;
    g_scale = dx / 96.0f;
    MONITORINFO mi{sizeof mi};
    GetMonitorInfoW(mon, &mi);
    const RECT &wa = mi.rcWork;
    int W = (int)std::ceil(S(kCardW + 2 * kShadow)), H = (int)std::ceil(S(kCardH + 2 * kShadow));
    int m = (int)S(kShadow), gap = (int)S(8);
    int x = std::clamp<int>(c.x - W / 2, wa.left + gap - m, wa.right - gap - W + m);
    int y;
    g_above = g_anchor.top >= wa.bottom - 2;
    if (g_above) y = g_anchor.top - gap - H + m; // taskbar at the bottom
    else y = g_anchor.bottom + gap - m;                                // taskbar at the top
    g_pos = POINT{x, y};
}

void ShowNow(bool fade)
{
    ComputePosition();
    Render();
    Log("card: show fade=%d pos=%ld,%ld size=%ldx%ld surface=%d", (int)fade, g_pos.x, g_pos.y, g_size.cx, g_size.cy,
        g_mem != nullptr);
    g_shown = true;
    if (fade)
    {
        g_fade = 1;
        Present(0);
        ShowWindow(g_wnd, SW_SHOWNOACTIVATE);
        SetTimer(g_wnd, kTimerFade, 15, nullptr);
    }
    else
    {
        g_fade = kFadeSteps;
        Present(255);
        ShowWindow(g_wnd, SW_SHOWNOACTIVATE);
    }
    SetWindowPos(g_wnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg)
    {
    case WM_TIMER:
        if (wp == kTimerDelay)
        {
            KillTimer(hwnd, kTimerDelay);
            Log("card: delay timer fired, key='%s'", g_key.c_str());
            if (!g_key.empty()) ShowNow(true);
        }
        else if (wp == kTimerFade)
        {
            ++g_fade;
            // ease-out
            float k = std::min(1.0f, g_fade / (float)kFadeSteps);
            Present((BYTE)(255 * (1 - (1 - k) * (1 - k) * (1 - k))));
            if (g_fade >= kFadeSteps) KillTimer(hwnd, kTimerFade);
        }
        return 0;
    case WM_NCHITTEST: return HTTRANSPARENT;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace

bool Init(HINSTANCE inst)
{
    g_inst = inst;
    WNDCLASSEXW wc{sizeof wc};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = kClass;
    if (!RegisterClassExW(&wc)) return false;
    g_wnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT,
                            kClass, L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, inst, nullptr);
    return g_wnd != nullptr;
}

void Show(const panel::Row &row, int64_t now, const RECT &anchor)
{
    if (!g_wnd) return;
    Log("card: Show key='%s' shown=%d anchor=%ld..%ld", row.info.key.c_str(), (int)g_shown, anchor.left, anchor.right);
    g_row = row;
    g_now = now;
    g_anchor = anchor;
    g_key = row.info.key;
    if (g_shown) ShowNow(false); // moving from one device to another: switch right away
    else SetTimer(g_wnd, kTimerDelay, kDelayMs, nullptr);
}

void Update(const panel::Row &row, int64_t now)
{
    if (!g_shown || row.info.key != g_key) return;
    g_row = row;
    g_now = now;
    Render();
    Present(g_fade >= kFadeSteps ? 255 : 0);
}

void Hide()
{
    if (!g_wnd) return;
    if (g_shown || !g_key.empty()) Log("card: Hide (shown=%d key='%s')", (int)g_shown, g_key.c_str());
    KillTimer(g_wnd, kTimerDelay);
    KillTimer(g_wnd, kTimerFade);
    if (g_shown) ShowWindow(g_wnd, SW_HIDE);
    g_shown = false;
    g_key.clear();
    FreeSurface();
}

const std::string &Key() { return g_key; }

} // namespace hovercard
