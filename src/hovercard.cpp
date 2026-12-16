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
constexpr int kFadeSteps = 7; // x 15 ms

// Layout in DIPs.
constexpr float kShadow = 14; // transparent margin around the card for the shadow
constexpr float kCardW = 320, kPad = 16;
constexpr float kChartTop = 234, kChartH = 74, kCardH = 348;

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

void Tile(Graphics &g, const Theme &t, const Fonts &f, const RectF &r, const std::wstring &label,
          const std::wstring &value, const Color &valueColor)
{
    FillRound(g, r, S(8), WithAlpha(t.text, 12));
    Font lf(&f.ui, S(11), FontStyleRegular, UnitPixel);
    Text(g, label, lf, t.sub, RectF(r.X + S(10), r.Y + S(8), r.Width - S(16), S(15)));
    // Shrink the value until it fits ("≈ 6 sa 20 dk" in a narrow tile) instead of cutting it off.
    float avail = r.Width - S(16), size = 14;
    while (size > 11)
    {
        Font probe(&f.semi, S(size), FontStyleRegular, UnitPixel);
        if (TextWidth(g, value, probe) <= avail) break;
        size -= 0.5f;
    }
    Font vf(&f.semi, S(size), FontStyleRegular, UnitPixel);
    Text(g, value, vf, valueColor, RectF(r.X + S(10), r.Y + S(25), r.Width - S(12), S(19)), StringAlignmentNear,
         StringAlignmentCenter);
}

void DrawChart(Graphics &g, const Theme &t, const Fonts &f, const RectF &area, Color lc)
{
    const int64_t span = 24 * 3600, now = g_now, from = now - span;
    Font small(&f.ui, S(10.5f), FontStyleRegular, UnitPixel);

    // Grid: 100 / 50 / 0 with labels on the left.
    const float labelW = S(24);
    RectF a(area.X + labelW, area.Y, area.Width - labelW, area.Height);
    Pen grid(WithAlpha(t.text, 26), 1);
    float dash[] = {3, 3};
    grid.SetDashPattern(dash, 2);
    const int levels[] = {100, 50, 0};
    for (int lv : levels)
    {
        float y = a.Y + a.Height * (1 - lv / 100.0f);
        g.DrawLine(&grid, a.X, y, a.X + a.Width, y);
        Text(g, std::to_wstring(lv), small, WithAlpha(t.sub, 200), RectF(area.X, y - S(7), labelW - S(6), S(14)),
             StringAlignmentFar, StringAlignmentCenter);
    }

    auto X = [&](int64_t ts) { return a.X + (float)(ts - from) / span * a.Width; };
    auto Y = [&](int p) { return a.Y + a.Height * (1 - p / 100.0f); };

    // Runs of connected samples without gaps (PC off / device away).
    struct Pt { PointF p; bool charging; };
    std::vector<std::vector<Pt>> runs;
    const Sample *prev = nullptr;
    int lastBefore = -1; // level just before the window, so the line starts at the left edge
    bool lastBeforeCharging = false;
    for (const Sample &s : g_row.spark)
    {
        if (s.percent < 0 || !s.connected)
        {
            prev = nullptr;
            continue;
        }
        if (s.t < from)
        {
            lastBefore = s.percent;
            lastBeforeCharging = s.charging;
            prev = &s;
            continue;
        }
        bool fresh = runs.empty() || !prev || s.t - prev->t > analytics::kGapMaxSec || prev->t < from;
        if (fresh) runs.emplace_back();
        if (runs.back().empty() && prev && prev->t < from && s.t - prev->t <= analytics::kGapMaxSec && lastBefore >= 0)
            runs.back().push_back({PointF(a.X, Y(lastBefore)), lastBeforeCharging});
        runs.back().push_back({PointF(X(s.t), Y(s.percent)), s.charging});
        prev = &s;
    }
    bool live = g_row.info.connected && !g_row.spark.empty() && now - g_row.spark.back().t <= analytics::kGapMaxSec;
    if (live && runs.empty() && g_row.spark.back().percent >= 0) // steady all day: one flat run
    {
        runs.emplace_back();
        runs.back().push_back({PointF(std::max(a.X, X(g_row.spark.back().t)), Y(g_row.spark.back().percent)),
                               g_row.spark.back().charging});
    }
    if (live && !runs.empty())
        runs.back().push_back({PointF(X(now), runs.back().back().p.Y), g_row.spark.back().charging});

    // Area under the line, fading out downwards.
    LinearGradientBrush areaBrush(PointF(0, a.Y), PointF(0, a.Y + a.Height + 1), WithAlpha(lc, 90), WithAlpha(lc, 0));
    for (auto &run : runs)
    {
        if (run.size() < 2) continue;
        std::vector<PointF> poly;
        poly.push_back(PointF(run.front().p.X, a.Y + a.Height));
        for (auto &q : run) poly.push_back(q.p);
        poly.push_back(PointF(run.back().p.X, a.Y + a.Height));
        g.FillPolygon(&areaBrush, poly.data(), (INT)poly.size());
    }
    for (auto &run : runs)
        for (size_t i = 1; i < run.size(); ++i)
        {
            Pen pen(run[i - 1].charging ? t.blue : lc, S(2));
            pen.SetStartCap(LineCapRound);
            pen.SetEndCap(LineCapRound);
            g.DrawLine(&pen, run[i - 1].p, run[i].p);
        }

    // "Now" marker: a vertical hairline and a dot with a halo.
    Pen nowLine(WithAlpha(t.text, 40), 1);
    nowLine.SetDashPattern(dash, 2);
    g.DrawLine(&nowLine, a.X + a.Width, a.Y, a.X + a.Width, a.Y + a.Height);
    if (live && !runs.empty())
    {
        PointF p = runs.back().back().p;
        Color dc = g_row.insight.charging ? t.blue : lc;
        SolidBrush halo(WithAlpha(dc, 60)), dot(dc);
        g.FillEllipse(&halo, p.X - S(6), p.Y - S(6), S(12), S(12));
        g.FillEllipse(&dot, p.X - S(3.5f), p.Y - S(3.5f), S(7), S(7));
    }
    if (runs.empty())
        Text(g, tx(L"Son 24 saatte veri yok", L"No data in the last 24 hours"), small, t.sub, a, StringAlignmentCenter, StringAlignmentCenter);

    // Time axis.
    float ty = a.Y + a.Height + S(6);
    Text(g, tx(L"24 sa önce", L"24 h ago"), small, t.sub, RectF(a.X, ty, S(90), S(14)));
    Text(g, tx(L"12 sa", L"12 h"), small, t.sub, RectF(a.X + a.Width / 2 - S(30), ty, S(60), S(14)), StringAlignmentCenter);
    Text(g, tx(L"Şimdi", L"Now"), small, t.sub, RectF(a.X + a.Width - S(60), ty, S(60), S(14)), StringAlignmentFar);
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
        FillRound(g, sr, S(12) + grow, Color((BYTE)(i == 1 ? 30 : 6), 0, 0, 0));
    }
    FillRound(g, card, S(12), t.card);
    {
        GraphicsPath border;
        RoundRectPath(border, card, S(12));
        Pen pen(t.border, 1);
        g.DrawPath(&pen, &border);
    }
    // A thin accent line on top in the level's color.
    {
        GraphicsPath clip;
        RoundRectPath(clip, card, S(12));
        g.SetClip(&clip);
        LinearGradientBrush accent(PointF(card.X, 0), PointF(card.X + card.Width, 0), WithAlpha(lc, 255),
                                   WithAlpha(lc, 40));
        g.FillRectangle(&accent, card.X, card.Y, card.Width, S(3));
        g.ResetClip();
    }

    const float x0 = card.X + S(kPad), w = card.Width - S(2 * kPad);
    auto Y = [&](float dip) { return card.Y + S(dip); };

    // Header: icon, name, connection.
    RectF ic(x0, Y(16), S(36), S(36));
    SolidBrush icBg(WithAlpha(lc, 46));
    g.FillEllipse(&icBg, ic);
    Font glyph(&f.icons, S(17), FontStyleRegular, UnitPixel);
    Text(g, KindGlyph(r.info.kind), glyph, lc, ic, StringAlignmentCenter, StringAlignmentCenter);
    Font name(&f.semi, S(14.5f), FontStyleRegular, UnitPixel);
    Font sub(&f.ui, S(12), FontStyleRegular, UnitPixel);
    Text(g, Widen(r.info.name), name, t.text, RectF(x0 + S(48), Y(16), w - S(48), S(20)));
    std::wstring conn = ViaText(r.info.via);
    if (!r.info.connected) conn += L" · " + FormatAgo(g_now - r.lastSeen);
    else conn += tx(L" · bağlı", L" · connected");
    Text(g, conn, sub, t.sub, RectF(x0 + S(48), Y(36), w - S(48), S(17)));

    // Big number and status chip.
    Font big(&f.semi, S(36), FontStyleRegular, UnitPixel);
    std::wstring pct = p >= 0 ? panel::PercentText(p) : L"—";
    float pw = TextWidth(g, pct, big);
    Text(g, pct, big, t.text, RectF(x0 - S(1), Y(62), pw + S(6), S(46)));
    Color chipColor;
    std::wstring chip = StatusChip(r, chipColor, t);
    Font chipFont(&f.semi, S(11.5f), FontStyleRegular, UnitPixel);
    float cw = TextWidth(g, chip, chipFont) + S(18);
    RectF chipRect(x0 + pw + S(12), Y(77), cw, S(22));
    FillRound(g, chipRect, S(11), WithAlpha(chipColor, 40));
    Text(g, chip, chipFont, chipColor, chipRect, StringAlignmentCenter, StringAlignmentCenter);
    if (in.charging && r.info.connected)
    {
        Font bolt(&f.icons, S(16), FontStyleRegular, UnitPixel);
        Text(g, L"", bolt, t.blue, RectF(x0 + w - S(20), Y(78), S(20), S(20)), StringAlignmentCenter,
             StringAlignmentCenter);
    }

    // Level bar with a gradient fill.
    RectF bar(x0, Y(114), w, S(8));
    FillRound(g, bar, S(4), t.track);
    if (p > 0)
    {
        RectF fill(bar.X, bar.Y, std::max(bar.Height, bar.Width * p / 100.0f), bar.Height);
        GraphicsPath path;
        RoundRectPath(path, fill, S(4));
        LinearGradientBrush gb(PointF(fill.X, 0), PointF(fill.X + fill.Width + 1, 0), WithAlpha(lc, 150), lc);
        g.FillPath(&gb, &path);
    }

    // Tiles: remaining / health / full charge.
    float tw = (w - S(16)) / 3, ty = Y(136), th = S(50);
    std::wstring remainLabel = in.charging ? tx(L"Dolmasına", L"Full in") : tx(L"Kalan", L"Remaining");
    std::wstring remain = tx(L"Öğreniyor", L"Learning");
    Color remainColor = t.sub;
    if (in.charging && r.info.connected)
    {
        if (in.percent >= 100) remain = tx(L"Doldu", L"Full"), remainColor = t.blue;
        else if (in.toFullHours > 0) remain = L"≈ " + FormatHours(in.toFullHours), remainColor = t.text;
    }
    else if (in.remainingHours > 0)
        remain = FormatHoursRange(in.remainingHoursLo, in.remainingHoursHi), remainColor = t.text;
    Tile(g, t, f, RectF(x0, ty, tw, th), remainLabel, remain, remainColor);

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
    Tile(g, t, f, RectF(x0 + tw + S(8), ty, tw, th), tx(L"Pil sağlığı", L"Battery health"), health, healthColor);

    Tile(g, t, f, RectF(x0 + 2 * (tw + S(8)), ty, tw, th), tx(L"Tam şarj", L"Full charge"),
         in.fullChargeHours > 0 ? L"≈ " + FormatHours(in.fullChargeHours) : std::wstring(L"—"),
         in.fullChargeHours > 0 ? t.text : t.sub);

    // One line of context under the tiles.
    std::wstring note;
    if (!in.charging && in.emptyAt > 0 && in.emptyAtLo > 0 && in.emptyAtHi > 0)
        note = tx(L"Tahmini bitiş: ", L"Runs out: ") + FormatWhenRange(in.emptyAtLo, in.emptyAtHi, g_now);
    else if (!in.charging && in.emptyAt > 0)
        note = tx(L"Tahmini bitiş: ", L"Runs out: ") + FormatWhen(in.emptyAt, g_now);
    else if (!in.charging && in.remainingDays > 0)
        note = tx(L"Bu tempoyla ≈ ", L"At this pace it lasts ≈ ") + FormatDays(in.remainingDays) + tx(L" yeter", L"");
    if (in.cycles >= 0.1 && note.size() < 30) // the end time comes first; cycles only when there is room
        note += (note.empty() ? L"" : L" · ") + FormatDecimal(in.cycles, 1) + tx(L" şarj döngüsü", L" charge cycles");
    if (note.empty())
        note = in.healthPct < 0 ? tx(L"Tahminler kullandıkça netleşir", L"Predictions improve as you use it") : L"";
    Text(g, note, sub, t.sub, RectF(x0, Y(194), w, S(17)));

    // Chart.
    Font section(&f.semi, S(12), FontStyleRegular, UnitPixel);
    Text(g, tx(L"Son 24 saat", L"Last 24 hours"), section, t.sub, RectF(x0, Y(214), w / 2, S(16)));
    {
        // legend: level and charging
        Font lg(&f.ui, S(10.5f), FontStyleRegular, UnitPixel);
        float lx = x0 + w;
        std::wstring chargeWord = tx(L"şarj", L"charging"), levelWord = tx(L"seviye", L"level");
        float wch = TextWidth(g, chargeWord, lg);
        lx -= wch;
        Text(g, chargeWord, lg, t.sub, RectF(lx, Y(215), wch + S(2), S(14)));
        SolidBrush b1(t.blue);
        g.FillEllipse(&b1, lx - S(10), Y(219.5f), S(6), S(6));
        float wlv = TextWidth(g, levelWord, lg);
        lx -= S(18) + wlv;
        Text(g, levelWord, lg, t.sub, RectF(lx, Y(215), wlv + S(2), S(14)));
        SolidBrush b2(chartColor);
        g.FillEllipse(&b2, lx - S(10), Y(219.5f), S(6), S(6));
    }
    DrawChart(g, t, f, RectF(x0, Y(kChartTop), w, S(kChartH)), chartColor);
}

void Present(BYTE alpha)
{
    if (!g_mem) return;
    POINT src{0, 0};
    BLENDFUNCTION blend{AC_SRC_OVER, 0, alpha, AC_SRC_ALPHA};
    UpdateLayeredWindow(g_wnd, nullptr, &g_pos, &g_size, g_mem, &src, 0, &blend, ULW_ALPHA);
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
    if (g_anchor.top >= wa.bottom - 2) y = g_anchor.top - gap - H + m; // taskbar at the bottom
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
            Present((BYTE)(255 * (1 - (1 - k) * (1 - k))));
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
