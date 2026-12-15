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

float S(float v) { return v * g_scale; }

float CardHeight(const Row &r) { return r.info.connected ? kCardFull : kCardOff; }

float ContentHeight()
{
    float h = kHeader;
    if (!g_model || g_model->rows.empty()) return h + kEmpty;
    for (size_t i = 0; i < g_model->rows.size(); ++i) h += CardHeight(g_model->rows[i]) + kGap;
    return h - kGap + kMargin;
}

void DrawSpark(Graphics &g, const Theme &t, const Row &r, const RectF &box, const Fonts &fonts)
{
    // "48 sa" caption on the left, the chart to its right.
    Font small(&fonts.ui, S(10), FontStyleRegular, UnitPixel);
    Text(g, tx(L"48 sa", L"48 h"), small, WithAlpha(t.sub, 170), RectF(box.X, box.Y, S(30), box.Height), StringAlignmentNear,
         StringAlignmentCenter);
    const RectF a(box.X + S(32), box.Y, box.Width - S(32), box.Height);
    const int64_t span = 48 * 3600;
    const int64_t now = g_model->now, from = now - span;
    Pen base(WithAlpha(t.sub, 60), 1);
    g.DrawLine(&base, a.X, a.Y + a.Height, a.X + a.Width, a.Y + a.Height);
    auto X = [&](int64_t ts) { return a.X + (float)(ts - from) / span * a.Width; };
    auto Y = [&](int p) { return a.Y + a.Height * (1 - p / 100.0f); };

    // Runs of connected samples without gaps.
    std::vector<std::vector<std::pair<PointF, bool>>> runs;
    const Sample *prev = nullptr;
    for (const Sample &s : r.spark)
    {
        if (s.percent < 0 || !s.connected || s.t < from)
        {
            prev = nullptr;
            continue;
        }
        if (!prev || s.t - prev->t > analytics::kGapMaxSec) runs.emplace_back();
        runs.back().push_back({PointF(X(s.t), Y(s.percent)), s.charging});
        prev = &s;
    }
    // Hold the last level up to now while the device is still connected.
    if (!runs.empty() && r.info.connected && !r.spark.empty() && now - r.spark.back().t <= analytics::kGapMaxSec)
        runs.back().push_back({PointF(X(now), runs.back().back().first.Y), r.spark.back().charging});

    bool any = false;
    Color lc = LevelColor(t, r.insight.percent, false);
    for (auto &run : runs)
    {
        if (run.size() < 2) continue;
        any = true;
        GraphicsPath area;
        std::vector<PointF> pts;
        pts.push_back(PointF(run.front().first.X, a.Y + a.Height));
        for (auto &p : run) pts.push_back(p.first);
        pts.push_back(PointF(run.back().first.X, a.Y + a.Height));
        area.AddPolygon(pts.data(), (INT)pts.size());
        SolidBrush fill(WithAlpha(lc, 38));
        g.FillPath(&fill, &area);
        for (size_t i = 1; i < run.size(); ++i)
        {
            Pen pen(run[i - 1].second ? t.blue : lc, S(1.6f));
            pen.SetStartCap(LineCapRound);
            pen.SetEndCap(LineCapRound);
            g.DrawLine(&pen, run[i - 1].first, run[i].first);
        }
    }
    if (!any)
        Text(g, tx(L"Grafik veri biriktikçe burada belirecek", L"The chart fills in as data comes in"), small, WithAlpha(t.sub, 200), a, StringAlignmentCenter,
             StringAlignmentCenter);
}

void DrawCard(Graphics &g, const Theme &t, const Row &r, const RectF &c, const Fonts &fonts)
{
    FillRound(g, c, S(10), t.card);
    {
        GraphicsPath p;
        RoundRectPath(p, c, S(10));
        Pen border(t.border, 1);
        g.DrawPath(&border, &p);
    }
    const auto &in = r.insight;
    bool conn = r.info.connected;
    int p = in.percent >= 0 ? in.percent : r.info.percent;
    bool charging = conn && in.charging;
    Color lc = LevelColor(t, p, charging);
    float x = c.X + S(14), y = c.Y + S(14), w = c.Width - S(28);

    // Icon
    RectF ic(x, y, S(36), S(36));
    SolidBrush icBg(WithAlpha(conn ? lc : t.sub, conn ? 44 : 28));
    g.FillEllipse(&icBg, ic);
    Font glyph(&fonts.icons, S(17), FontStyleRegular, UnitPixel);
    Text(g, KindGlyph(r.info.kind), glyph, conn ? lc : t.sub, ic, StringAlignmentCenter, StringAlignmentCenter);

    // Percent (right)
    Font big(&fonts.semi, S(24), FontStyleRegular, UnitPixel);
    std::wstring pct = p >= 0 ? PercentText(p) : (r.info.levelText.empty() ? L"—" : Widen(r.info.levelText));
    float pw = TextWidth(g, pct, big);
    Text(g, pct, big, conn ? t.text : t.sub, RectF(x + w - pw - S(2), y - S(2), pw + S(4), S(32)));
    if (charging)
    {
        Font bolt(&fonts.icons, S(15), FontStyleRegular, UnitPixel);
        Text(g, L"", bolt, t.blue, RectF(x + w - pw - S(24), y + S(7), S(18), S(18)), StringAlignmentCenter);
    }

    // Name and subtitle
    float nameW = w - S(48) - pw - S(32);
    Font name(&fonts.semi, S(14), FontStyleRegular, UnitPixel);
    Font sub(&fonts.ui, S(12), FontStyleRegular, UnitPixel);
    Text(g, Widen(r.info.name), name, conn ? t.text : t.sub, RectF(x + S(48), y, nameW, S(19)));
    std::wstring subText = ViaText(r.info.via);
    if (!conn)
        subText = tx(L"Bağlı değil · ", L"Not connected · ") + FormatAgo(g_model->now - r.lastSeen) +
                  (subText.empty() ? L"" : L" · " + subText);
    else if (r.info.asleep) subText += tx(L" · uyku modunda", L" · asleep");
    Text(g, subText, sub, t.sub, RectF(x + S(48), y + S(19), nameW, S(17)));
    if (!conn) return;

    // Level bar
    RectF bar(x, y + S(46), w, S(6));
    FillRound(g, bar, S(3), t.track);
    if (p > 0) FillRound(g, RectF(bar.X, bar.Y, std::max(bar.Height, bar.Width * p / 100.0f), bar.Height), S(3), lc);

    // Prediction and health lines
    Font line(&fonts.ui, S(12.5f), FontStyleRegular, UnitPixel);
    Font lineGlyph(&fonts.icons, S(12), FontStyleRegular, UnitPixel);
    float y1 = y + S(61), y2 = y + S(81);
    Text(g, charging ? L"" : L"", lineGlyph, t.sub, RectF(x, y1 + S(2), S(14), S(14)));
    Text(g, PredictionText(r), line, t.text, RectF(x + S(20), y1, w - S(20), S(18)));

    Color hc = t.sub;
    if (in.healthPct >= 0) hc = in.healthPct >= 80 ? t.green : in.healthPct >= 60 ? t.amber : t.red;
    Text(g, L"", lineGlyph, hc, RectF(x, y2 + S(2), S(14), S(14)));
    Text(g, HealthText(r), line, in.healthPct >= 0 ? t.text : t.sub, RectF(x + S(20), y2, w - S(20), S(18)));

    DrawSpark(g, t, r, RectF(x, y + S(104), w, S(26)), fonts);
}

void Paint(HWND hwnd, HDC hdc)
{
    RECT rc;
    GetClientRect(hwnd, &rc);
    int W = rc.right, H = rc.bottom;
    HDC mem = CreateCompatibleDC(hdc);
    HBITMAP bmp = CreateCompatibleBitmap(hdc, W, H);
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
    SetWindowPos(hwnd, HWND_TOPMOST, x, y, w, h, SWP_NOACTIVATE);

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

std::wstring PredictionText(const Row &r)
{
    const auto &in = r.insight;
    if (in.charging)
    {
        if (in.percent >= 100) return tx(L"Doldu — şarjdan çıkarabilirsin", L"Full — you can unplug it");
        if (in.toFullHours > 0) return tx(L"Dolmasına ≈ ", L"Full in ≈ ") + FormatHours(in.toFullHours);
        return tx(L"Şarj oluyor · dolma süresi öğreniliyor", L"Charging · learning how long it takes");
    }
    if (in.remainingHours > 0)
    {
        std::wstring s = FormatHoursRange(in.remainingHoursLo, in.remainingHoursHi) + tx(L" kullanım", L" of use");
        // When it runs out, from the usage habits; until they are learned, the average days left.
        if (in.emptyAt > 0) s += tx(L" · bitiş ", L" · runs out ") + FormatWhen(in.emptyAt, g_model->now);
        else if (in.remainingDays > 0) s += tx(L" · ≈ ", L" · lasts ≈ ") + FormatDays(in.remainingDays) + tx(L" yeter", L"");
        return s;
    }
    return tx(L"Kalan süre öğreniliyor — biraz kullanım gerekli", L"Learning the remaining time — needs a little use");
}

std::wstring HealthText(const Row &r)
{
    const auto &in = r.insight;
    std::wstring s;
    if (in.healthPct >= 0) s = tx(L"Pil sağlığı ", L"Battery health ") + PercentText(in.healthPct);
    else
        s = tx(L"Sağlık öğreniliyor (", L"Learning health (") + std::to_wstring(in.healthSegments) + L"/" +
            std::to_wstring(analytics::kHealthMinSegments) + tx(L" şarj)", L" charges)");
    if (in.fullChargeHours > 0) s += tx(L" · tam şarj ≈ ", L" · full charge ≈ ") + FormatHours(in.fullChargeHours);
    if (in.cycles >= 0.1) s += L" · " + FormatDecimal(in.cycles, 1) + tx(L" döngü", L" cycles");
    return s;
}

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
    return CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, kClass, L"Phevy Battery", WS_POPUP, 0, 0, 10, 10, owner,
                           nullptr, g_inst, nullptr);
}

void Show(HWND hwnd, const RECT &anchor)
{
    g_anchor = anchor;
    Layout(hwnd);
    ShowWindow(hwnd, SW_SHOW);
    SetForegroundWindow(hwnd);
    InvalidateRect(hwnd, nullptr, FALSE);
}

void Hide(HWND hwnd)
{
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
