#include "panel.h"

#include <dwmapi.h>
#include <gdiplus.h>
#include <shellscalingapi.h>

#include <algorithm>
#include <cmath>

#include "draw.h"
#include "text.h"

using namespace Gdiplus;
using namespace draw;

namespace panel {

namespace {

const wchar_t kClass[] = L"PhevyBatteryPanel";

// Layout in DIPs (scaled by the monitor's DPI).
constexpr float kWidth = 372, kMargin = 12, kHeader = 58, kCardFull = 156, kCardOff = 64, kGap = 8, kEmpty = 96;

ULONG_PTR g_gdipToken = 0;
HINSTANCE g_inst = nullptr;
const Model *g_model = nullptr;
HWND g_owner = nullptr;
ULONGLONG g_lastAutoHide = 0;
float g_scale = 1;
bool g_hoverRefresh = false;
bool g_hoverSettings = false;
bool g_useRegion = false;
bool g_activated = false; // the panel got focus since it was shown (only then does losing focus close it)
RECT g_anchor{};
RectF g_refreshRect, g_settingsRect;

// Opening: the panel floats up as it fades in while the rings and bars fill. 0..kOpenSteps.
constexpr UINT_PTR kTimerOpen = 1;
constexpr int kOpenSteps = 18; // x 15 ms
constexpr float kRise = 14;
int g_step = kOpenSteps;
POINT g_home{}; // where the panel comes to rest

float Progress() // eased 0..1
{
    const float k = 1 - g_step / (float)kOpenSteps;
    return 1 - k * k * k;
}

void Settle(HWND hwnd) // position and opacity for the current step
{
    const float k = Progress();
    SetWindowPos(hwnd, nullptr, g_home.x, g_home.y + (int)std::lround(kRise * g_scale * (1 - k)), 0, 0,
                 SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    SetLayeredWindowAttributes(hwnd, 0, (BYTE)std::lround(255 * std::min(1.0f, k * 1.25f)), LWA_ALPHA);
}

float S(float v) { return v * g_scale; }

float CardHeight(const Row &r) { return r.info.connected ? kCardFull : kCardOff; }

float ContentHeight()
{
    float h = kHeader;
    if (!g_model || g_model->rows.empty()) return h + kEmpty;
    for (size_t i = 0; i < g_model->rows.size(); ++i) h += CardHeight(g_model->rows[i]) + kGap;
    return h - kGap + kMargin;
}

// A small rounded label with an icon; returns the x after it.
float Chip(Graphics &g, const Theme &t, const Fonts &fonts, float x, float y, const wchar_t *icon, const Color &ic,
           const std::wstring &text)
{
    Font label(&fonts.ui, S(11.5f), FontStyleRegular, UnitPixel);
    Font glyph(&fonts.icons, S(11), FontStyleRegular, UnitPixel);
    const float tw = TextWidth(g, text, label), lead = icon ? S(23) : S(9), width = lead + tw + S(10);
    FillRound(g, RectF(x, y, width, S(22)), S(11), WithAlpha(t.text, 13));
    if (icon)
        Text(g, icon, glyph, ic, RectF(x + S(8), y, S(13), S(22)), StringAlignmentCenter, StringAlignmentCenter, false);
    Text(g, text, label, t.sub, RectF(x + lead, y, tw + S(4), S(22)), StringAlignmentNear, StringAlignmentCenter, false);
    return x + width + S(6);
}

void DrawCard(Graphics &g, const Theme &t, const Row &r, const RectF &c, const Fonts &fonts)
{
    FillRound(g, c, S(12), t.card);
    {
        GraphicsPath p;
        RoundRectPath(p, c, S(12));
        Pen border(t.border, 1);
        g.DrawPath(&border, &p);
    }
    const auto &in = r.insight;
    const bool conn = r.info.connected;
    const int p = in.percent >= 0 ? in.percent : r.info.percent;
    const bool charging = conn && in.charging;
    const Color lc = conn ? LevelColor(t, p, charging) : t.sub;
    const float x = c.X + S(14), y = c.Y + S(14), w = c.Width - S(28);

    // The level: a ring with the number in it (small and grey while away).
    const float d = conn ? S(64) : S(36);
    Ring(g, t, RectF(x, y, d, d), conn ? S(5.5f) : S(3), p, conn ? lc : WithAlpha(t.sub, 150), Progress());
    const std::wstring pct = p >= 0 ? PercentText(p) : (r.info.levelText.empty() ? L"—" : Widen(r.info.levelText));
    Font big(&fonts.semi, S(!conn ? 10.5f : p >= 100 ? 16.0f : 19.0f), FontStyleRegular, UnitPixel);
    Text(g, pct, big, conn ? t.text : t.sub, RectF(x, y, d, d), StringAlignmentCenter, StringAlignmentCenter, false);

    // Beside it: name, connection, and what is left.
    const float nx = x + d + S(14), nw = w - d - S(14);
    Font name(&fonts.semi, S(14.5f), FontStyleRegular, UnitPixel);
    Font sub(&fonts.ui, S(11.5f), FontStyleRegular, UnitPixel);
    Font glyph(&fonts.icons, S(11.5f), FontStyleRegular, UnitPixel);
    Text(g, Widen(r.info.name), name, conn ? t.text : t.sub, RectF(nx, y - S(1), nw - S(20), S(19)));
    Text(g, KindGlyph(r.info.kind), glyph, t.sub, RectF(x + w - S(16), y, S(16), S(16)), StringAlignmentCenter,
         StringAlignmentCenter, false);
    std::wstring subText = ViaText(r.info.via);
    if (!conn)
        subText = tx(L"Bağlı değil · ", L"Not connected · ") + FormatAgo(g_model->now - r.lastSeen) +
                  (subText.empty() ? L"" : L" · " + subText);
    else if (r.info.asleep) subText += tx(L" · uyku modunda", L" · asleep");
    Text(g, subText, sub, t.sub, RectF(nx, y + S(18), nw, S(16)));
    if (!conn) return;

    std::wstring value = tx(L"Öğreniyor…", L"Learning…"), note = tx(L"Kalan süre için biraz kullanım gerekli",
                                                                   L"Needs a little use to tell the time left");
    Color vc = t.sub;
    if (charging)
    {
        vc = t.blue;
        note.clear();
        if (in.percent >= 100) value = tx(L"Doldu", L"Full"), note = tx(L"Şarjdan çıkarabilirsin", L"You can unplug it");
        else if (in.toFullHours > 0) value = tx(L"Dolmasına ≈ ", L"Full in ≈ ") + FormatHours(in.toFullHours);
        else value = tx(L"Şarj oluyor", L"Charging"), note = tx(L"Dolma süresi öğreniliyor", L"Learning how long it takes");
    }
    else if (in.remainingHours > 0)
    {
        value = FormatHoursRange(in.remainingHoursLo, in.remainingHoursHi) + tx(L" kaldı", L" left");
        vc = t.text;
        note.clear();
        // When it runs out, from the usage habits; until they are learned, the average days left.
        if (in.emptyAt > 0) note = tx(L"Biter: ", L"Runs out: ") + FormatWhen(in.emptyAt, g_model->now);
        else if (in.remainingDays > 0)
            note = tx(L"Bu tempoyla ≈ ", L"At this pace ≈ ") + FormatDays(in.remainingDays) + tx(L" yeter", L"");
    }
    Font vf(&fonts.semi, S(15), FontStyleRegular, UnitPixel);
    Text(g, value, vf, vc, RectF(nx, y + S(36), nw, S(20)));
    Text(g, note, sub, t.sub, RectF(nx, y + S(54), nw, S(16)));

    // Health, full charge and cycles as chips.
    const float cy = y + S(73);
    Color hc = t.sub;
    if (in.healthPct >= 0) hc = in.healthPct >= 80 ? t.green : in.healthPct >= 60 ? t.amber : t.red;
    float cx = Chip(g, t, fonts, x, cy, L"\uEB51", hc,
                    in.healthPct >= 0 ? tx(L"Sağlık ", L"Health ") + PercentText(in.healthPct)
                                      : tx(L"Sağlık ", L"Health ") + std::to_wstring(in.healthSegments) + L"/" +
                                            std::to_wstring(analytics::kHealthMinSegments));
    if (in.fullChargeHours > 0)
        cx = Chip(g, t, fonts, cx, cy, L"\uE945", t.sub, L"≈ " + FormatHours(in.fullChargeHours));
    if (in.cycles >= 0.1) Chip(g, t, fonts, cx, cy, nullptr, t.sub, FormatDecimal(in.cycles, 1) + tx(L" döngü", L" cycles"));

    // The last 48 hours.
    Font small(&fonts.ui, S(10), FontStyleRegular, UnitPixel);
    Text(g, tx(L"48 sa", L"48 h"), small, WithAlpha(t.sub, 170), RectF(x, y + S(100), S(30), S(28)),
         StringAlignmentNear, StringAlignmentFar);
    HourBars(g, t, r.spark, conn, g_model->now, 48, RectF(x + S(32), y + S(100), w - S(32), S(28)), S(2),
             LevelColor(t, p, false), Progress());
}

void Paint(HWND hwnd, HDC hdc)
{
    RECT rc;
    GetClientRect(hwnd, &rc);
    int W = rc.right, H = rc.bottom;
    HDC mem = CreateCompatibleDC(hdc);
    HBITMAP bmp = CreateBackBuffer(W, H);
    HGDIOBJ old = SelectObject(mem, bmp);
    {
        Graphics g(mem);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
        g.SetPixelOffsetMode(PixelOffsetModeHalf);
        Theme t = CurrentTheme();
        Fonts fonts;
        SolidBrush bg(t.bg);
        g.FillRectangle(&bg, 0, 0, W, H);
        if (g_useRegion)
        {
            Pen border(t.border, 1);
            g.DrawRectangle(&border, 0, 0, W - 1, H - 1);
        }

        // Header
        Font title(&fonts.semi, S(16), FontStyleRegular, UnitPixel);
        Font sub(&fonts.ui, S(12), FontStyleRegular, UnitPixel);
        Text(g, L"Phevy Battery", title, t.text, RectF(S(16), S(12), W - S(110), S(22)));
        std::wstring status = g_model ? g_model->status : L"";
        if (g_model && g_model->busy) status = tx(L"Güncelleniyor…", L"Updating…");
        Text(g, status, sub, t.sub, RectF(S(16), S(34), W - S(110), S(17)));
        g_refreshRect = RectF(W - S(16) - S(32), S(13), S(32), S(32));
        g_settingsRect = RectF(g_refreshRect.X - S(36), S(13), S(32), S(32));
        if (g_hoverRefresh) FillRound(g, g_refreshRect, S(6), t.hover);
        if (g_hoverSettings) FillRound(g, g_settingsRect, S(6), t.hover);
        Font icon(&fonts.icons, S(15), FontStyleRegular, UnitPixel);
        Text(g, L"\uE713", icon, t.text, g_settingsRect, StringAlignmentCenter, StringAlignmentCenter);
        Text(g, L"", icon, g_model && g_model->busy ? t.sub : t.text, g_refreshRect, StringAlignmentCenter,
             StringAlignmentCenter);

        // Cards
        float y = S(kHeader);
        float x = S(kMargin), cw = W - S(kMargin) * 2;
        if (!g_model || g_model->rows.empty())
        {
            RectF box(x, y, cw, S(kEmpty - kMargin));
            FillRound(g, box, S(10), t.card);
            Font name(&fonts.semi, S(14), FontStyleRegular, UnitPixel);
            Text(g, g_model && g_model->busy ? tx(L"Cihazlar aranıyor…", L"Looking for devices…")
                                             : tx(L"Pil bilgisi veren cihaz bulunamadı", L"No devices with battery info found"),
                 name, t.text, RectF(box.X, box.Y + S(20), box.Width, S(20)), StringAlignmentCenter);
            Text(g, tx(L"Kablosuz cihazını aç; ilk okuma birkaç saniye sürebilir.",
                       L"Turn on your wireless device; the first read can take a few seconds."), sub, t.sub,
                 RectF(box.X, box.Y + S(44), box.Width, S(18)), StringAlignmentCenter);
        }
        else
            for (const Row &r : g_model->rows)
            {
                float ch = S(CardHeight(r));
                if (y + ch > H) break;
                DrawCard(g, t, r, RectF(x, y, cw, ch), fonts);
                y += ch + S(kGap);
            }
    }
    BitBlt(hdc, 0, 0, W, H, mem, 0, 0, SRCCOPY);
    SelectObject(mem, old);
    DeleteObject(bmp);
    DeleteDC(mem);
}

void Layout(HWND hwnd)
{
    POINT pt{(g_anchor.left + g_anchor.right) / 2, (g_anchor.top + g_anchor.bottom) / 2};
    if (IsRectEmpty(&g_anchor)) GetCursorPos(&pt);
    HMONITOR mon = MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{sizeof mi};
    GetMonitorInfoW(mon, &mi);
    UINT dx = 96, dy = 96;
    if (FAILED(GetDpiForMonitor(mon, MDT_EFFECTIVE_DPI, &dx, &dy))) dx = 96;
    g_scale = dx / 96.0f;

    const RECT &wa = mi.rcWork, &full = mi.rcMonitor;
    int m = (int)S(kMargin);
    int w = (int)S(kWidth);
    int h = std::min((int)std::ceil(S(ContentHeight())), (int)(wa.bottom - wa.top) - 2 * m);
    int x, y;
    if (wa.top > full.top) // taskbar on top
    {
        x = std::clamp<int>(pt.x - w / 2, wa.left + m, wa.right - w - m);
        y = wa.top + m;
    }
    else if (wa.left > full.left) // left
    {
        x = wa.left + m;
        y = std::clamp<int>(pt.y - h / 2, wa.top + m, wa.bottom - h - m);
    }
    else if (wa.right < full.right) // right
    {
        x = wa.right - w - m;
        y = std::clamp<int>(pt.y - h / 2, wa.top + m, wa.bottom - h - m);
    }
    else // bottom (or auto-hidden taskbar)
    {
        x = wa.right - w - m;
        y = wa.bottom - h - m;
    }
    g_home = POINT{x, y};
    SetWindowPos(hwnd, HWND_TOPMOST, x, y, w, h, SWP_NOACTIVATE);
    Settle(hwnd);

    int pref = 2; // DWMWCP_ROUND (Windows 11)
    g_useRegion = FAILED(DwmSetWindowAttribute(hwnd, 33, &pref, sizeof pref));
    if (g_useRegion) SetWindowRgn(hwnd, CreateRoundRectRgn(0, 0, w + 1, h + 1, (int)S(16), (int)S(16)), TRUE);
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg)
    {
    case WM_PAINT:
    {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        Paint(hwnd, hdc);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_TIMER:
        if (wp == kTimerOpen)
        {
            if (++g_step >= kOpenSteps) g_step = kOpenSteps, KillTimer(hwnd, kTimerOpen);
            Settle(hwnd);
            InvalidateRect(hwnd, nullptr, FALSE);
            UpdateWindow(hwnd);
        }
        return 0;
    case WM_ACTIVATE:
        if (LOWORD(wp) != WA_INACTIVE) g_activated = true;
        else if (g_activated && IsWindowVisible(hwnd))
        {
            g_lastAutoHide = GetTickCount64();
            Hide(hwnd);
        }
        return 0;
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) Hide(hwnd);
        if (wp == VK_F5) PostMessageW(g_owner, WM_COMMAND, kCmdRefresh, 0);
        return 0;
    case WM_MOUSEMOVE:
    {
        REAL mx = (REAL)(short)LOWORD(lp), my = (REAL)(short)HIWORD(lp);
        bool hover = g_refreshRect.Contains(mx, my), hoverSet = g_settingsRect.Contains(mx, my);
        if (hover != g_hoverRefresh || hoverSet != g_hoverSettings)
        {
            g_hoverRefresh = hover;
            g_hoverSettings = hoverSet;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        TRACKMOUSEEVENT tme{sizeof tme, TME_LEAVE, hwnd, 0};
        TrackMouseEvent(&tme);
        return 0;
    }
    case WM_MOUSELEAVE:
        if (g_hoverRefresh || g_hoverSettings)
        {
            g_hoverRefresh = g_hoverSettings = false;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    case WM_LBUTTONUP:
        if (g_refreshRect.Contains((REAL)(short)LOWORD(lp), (REAL)(short)HIWORD(lp)))
            PostMessageW(g_owner, WM_COMMAND, kCmdRefresh, 0);
        else if (g_settingsRect.Contains((REAL)(short)LOWORD(lp), (REAL)(short)HIWORD(lp)))
            PostMessageW(g_owner, WM_COMMAND, kCmdSettings, 0);
        return 0;
    case WM_SETTINGCHANGE: InvalidateRect(hwnd, nullptr, FALSE); return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace

std::wstring PercentText(int p) { return FormatPercent(p); }

bool Init(HINSTANCE inst)
{
    g_inst = inst;
    GdiplusStartupInput in;
    if (GdiplusStartup(&g_gdipToken, &in, nullptr) != Ok) return false;
    WNDCLASSEXW wc{sizeof wc};
    wc.style = CS_DROPSHADOW;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = kClass;
    return RegisterClassExW(&wc) != 0;
}

void Shutdown()
{
    if (g_gdipToken) GdiplusShutdown(g_gdipToken);
    g_gdipToken = 0;
}

HWND Create(HWND owner, const Model *model)
{
    g_owner = owner;
    g_model = model;
    return CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_LAYERED, kClass, L"Phevy Battery", WS_POPUP, 0, 0, 10, 10, owner,
                           nullptr, g_inst, nullptr);
}

void Show(HWND hwnd, const RECT &anchor)
{
    g_anchor = anchor;
    BOOL animate = TRUE; // Windows' "animation effects"
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animate, 0);
    g_step = animate && !Visible(hwnd) ? 0 : kOpenSteps;
    Layout(hwnd);
    ShowWindow(hwnd, SW_SHOW);
    if (g_step < kOpenSteps) SetTimer(hwnd, kTimerOpen, 15, nullptr);
    SetForegroundWindow(hwnd);
    InvalidateRect(hwnd, nullptr, FALSE);
}

void Hide(HWND hwnd)
{
    KillTimer(hwnd, kTimerOpen);
    g_step = kOpenSteps;
    ShowWindow(hwnd, SW_HIDE);
    g_hoverRefresh = g_hoverSettings = false;
    g_activated = false;
    // Give back the memory used while drawing.
    SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1);
}

bool Visible(HWND hwnd) { return IsWindowVisible(hwnd) != FALSE; }

void Refresh(HWND hwnd)
{
    if (!Visible(hwnd)) return;
    Layout(hwnd);
    InvalidateRect(hwnd, nullptr, FALSE);
}

ULONGLONG LastAutoHideTick() { return g_lastAutoHide; }

} // namespace panel
