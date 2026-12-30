#include "menu.h"

#include <dwmapi.h>
#include <gdiplus.h>
#include <shellscalingapi.h>
#include <windowsx.h>

#include <algorithm>

#include "draw.h"
#include "text.h"

using namespace Gdiplus;
using namespace draw;

namespace menu {

namespace {

const wchar_t kClass[] = L"PhevyBatteryMenu";

// Layout in DIPs (scaled by the monitor's DPI).
constexpr float kWidth = 264, kPad = 6, kHeader = 52, kDevice = 34, kItem = 34, kSep = 9;

HWND g_wnd = nullptr, g_owner = nullptr;
std::wstring g_version;
std::vector<Device> g_devices;
std::vector<Item> g_items;
std::vector<RectF> g_rects; // of the items, in pixels
int g_hot = -1;
float g_scale = 1;

float S(float v) { return v * g_scale; }

// Where each item goes; returns the window's height in pixels.
int Layout()
{
    float y = S(kHeader);
    if (!g_devices.empty()) y += S(kSep + kDevice * g_devices.size());
    y += S(kSep);
    g_rects.clear();
    for (const Item &it : g_items)
    {
        if (it.separator) y += S(kSep);
        g_rects.push_back(RectF(S(kPad), y, S(kWidth - 2 * kPad), S(kItem)));
        y += S(kItem);
    }
    return (int)(y + S(kPad));
}

void Paint(HWND hwnd, HDC hdc)
{
    RECT rc;
    GetClientRect(hwnd, &rc);
    const int w = rc.right, h = rc.bottom;
    HDC mem = CreateCompatibleDC(hdc);
    HBITMAP bmp = CreateBackBuffer(w, h);
    HGDIOBJ old = SelectObject(mem, bmp);
    const Theme t = CurrentTheme();
    {
        Graphics g(mem);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(PixelOffsetModeHalf);
        g.Clear(t.bg);
        Fonts fonts;
        Font title(&fonts.semi, S(14), FontStyleRegular, UnitPixel);
        Font body(&fonts.ui, S(13), FontStyleRegular, UnitPixel);
        Font small(&fonts.ui, S(11), FontStyleRegular, UnitPixel);
        Font icon(&fonts.icons, S(14), FontStyleRegular, UnitPixel);

        Text(g, L"Phevy Battery", title, t.text, RectF(S(52), S(9), S(kWidth - 60), S(19)));
        Text(g, tx(L"Sürüm ", L"Version ") + g_version, small, t.sub, RectF(S(52), S(28), S(kWidth - 60), S(16)));

        Pen line(t.border, 1);
        auto separator = [&](float y) { g.DrawLine(&line, S(14), y, S(kWidth - 14), y); };
        float y = S(kHeader);
        if (!g_devices.empty())
        {
            separator(y + S(kSep) / 2);
            y += S(kSep);
            for (const Device &d : g_devices)
            {
                const Color level = LevelColor(t, d.percent, d.charging);
                Text(g, KindGlyph(d.kind), icon, level, RectF(S(14), y, S(24), S(kDevice)), StringAlignmentCenter,
                     StringAlignmentCenter, false);
                Text(g, d.name, small, t.text, RectF(S(48), y + S(4), S(kWidth - 122), S(16)));
                Text(g, (d.charging ? L"⚡ " : L"") + FormatPercent(d.percent), small, level,
                     RectF(S(kWidth - 72), y + S(4), S(58), S(16)), StringAlignmentFar);
                const RectF bar(S(48), y + S(23), S(kWidth - 62), S(4));
                FillRound(g, bar, S(2), t.track);
                if (d.percent > 0)
                    FillRound(g, RectF(bar.X, bar.Y, std::max(bar.Height, bar.Width * d.percent / 100), bar.Height),
                              S(2), level);
                y += S(kDevice);
            }
        }
        separator(y + S(kSep) / 2);

        for (size_t i = 0; i < g_items.size(); ++i)
        {
            const Item &it = g_items[i];
            const RectF &r = g_rects[i];
            if (it.separator) separator(r.Y - S(kSep) / 2);
            const bool hot = (int)i == g_hot;
            const Color accent = it.style == Style::Danger ? t.red : it.style == Style::Accent ? t.green : t.accent;
            const bool colored = it.style == Style::Accent || (hot && it.style == Style::Danger);
            if (it.style == Style::Accent) FillRound(g, r, S(7), WithAlpha(t.green, hot ? 70 : 38));
            else if (hot) FillRound(g, r, S(7), it.style == Style::Danger ? WithAlpha(t.red, 38) : t.hover);
            // The icon lights up in the app's green (red for Exit) under the pointer.
            Text(g, it.glyph, icon, hot || colored ? accent : t.sub, RectF(r.X + S(8), r.Y, S(24), r.Height),
                 StringAlignmentCenter, StringAlignmentCenter, false);
            Text(g, it.text, body, colored ? accent : t.text, RectF(r.X + S(42), r.Y, r.Width - S(48), r.Height),
                 StringAlignmentNear, StringAlignmentCenter);
        }
    }
    const int logo = (int)S(30);
    if (HICON mark = (HICON)LoadImageW((HINSTANCE)GetWindowLongPtrW(hwnd, GWLP_HINSTANCE), MAKEINTRESOURCEW(1),
                                       IMAGE_ICON, logo, logo, LR_DEFAULTCOLOR))
    {
        DrawIconEx(mem, (int)S(12), (int)S(11), mark, logo, logo, 0, nullptr, DI_NORMAL);
        DestroyIcon(mark);
    }
    BitBlt(hdc, 0, 0, w, h, mem, 0, 0, SRCCOPY);
    SelectObject(mem, old);
    DeleteObject(bmp);
    DeleteDC(mem);
}

int HitTest(LPARAM lp)
{
    for (size_t i = 0; i < g_rects.size(); ++i)
        if (g_rects[i].Contains((REAL)GET_X_LPARAM(lp), (REAL)GET_Y_LPARAM(lp))) return (int)i;
    return -1;
}

void SetHot(int i)
{
    if (i == g_hot) return;
    g_hot = i;
    InvalidateRect(g_wnd, nullptr, FALSE);
}

void Choose(int i)
{
    if (i < 0 || i >= (int)g_items.size()) return;
    const UINT id = g_items[i].id;
    const HWND owner = g_owner;
    Hide();
    PostMessageW(owner, WM_COMMAND, id, 0);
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
    case WM_MOUSEMOVE:
    {
        SetHot(HitTest(lp));
        TRACKMOUSEEVENT tme{sizeof tme, TME_LEAVE, hwnd, 0};
        TrackMouseEvent(&tme);
        return 0;
    }
    case WM_MOUSELEAVE: SetHot(-1); return 0;
    case WM_LBUTTONUP:
    case WM_RBUTTONUP: Choose(HitTest(lp)); return 0;
    case WM_KEYDOWN:
    {
        const int n = (int)g_items.size();
        if (wp == VK_ESCAPE) Hide();
        else if (wp == VK_DOWN) SetHot((g_hot + 1) % n);
        else if (wp == VK_UP) SetHot(g_hot <= 0 ? n - 1 : g_hot - 1);
        else if (wp == VK_HOME) SetHot(0);
        else if (wp == VK_END) SetHot(n - 1);
        else if (wp == VK_RETURN || wp == VK_SPACE) Choose(g_hot);
        return 0;
    }
    case WM_ACTIVATE:
        if (LOWORD(wp) == WA_INACTIVE) Hide();
        return 0;
    case WM_DESTROY:
        g_wnd = nullptr;
        // Give back the memory used while drawing.
        SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace

void Show(HINSTANCE inst, HWND owner, const std::wstring &version, std::vector<Device> devices,
          std::vector<Item> items)
{
    Hide();
    static bool registered = false;
    if (!registered)
    {
        WNDCLASSEXW wc{sizeof wc};
        wc.style = CS_DROPSHADOW;
        wc.lpfnWndProc = WndProc;
        wc.hInstance = inst;
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        wc.lpszClassName = kClass;
        registered = RegisterClassExW(&wc) != 0;
    }
    g_owner = owner;
    g_version = version;
    g_devices = std::move(devices);
    g_items = std::move(items);
    g_hot = -1;

    POINT pt;
    GetCursorPos(&pt);
    HMONITOR mon = MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST);
    UINT dx = 96, dy = 96;
    GetDpiForMonitor(mon, MDT_EFFECTIVE_DPI, &dx, &dy);
    g_scale = dx / 96.0f;
    MONITORINFO mi{sizeof mi};
    GetMonitorInfoW(mon, &mi);
    const int w = (int)S(kWidth), h = Layout(), m = (int)S(8);
    // Above the pointer like a tray menu, inside the work area.
    const RECT &wa = mi.rcWork;
    const int x = std::max<int>(wa.left + m, std::min<int>(pt.x, wa.right - w - m));
    const int y = std::max<int>(wa.top + m, std::min<int>(pt.y - h, wa.bottom - h - m));

    g_wnd = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, kClass, L"Phevy Battery", WS_POPUP, x, y, w, h, owner,
                            nullptr, inst, nullptr);
    if (!g_wnd) return;
    int pref = 2; // DWMWCP_ROUND (Windows 11); Windows 10 gets a rounded region
    if (FAILED(DwmSetWindowAttribute(g_wnd, 33, &pref, sizeof pref)))
        SetWindowRgn(g_wnd, CreateRoundRectRgn(0, 0, w + 1, h + 1, (int)S(16), (int)S(16)), FALSE);
    ShowWindow(g_wnd, SW_SHOW);
    SetForegroundWindow(g_wnd);
}

void Hide()
{
    if (HWND w = g_wnd)
    {
        g_wnd = nullptr; // DestroyWindow deactivates it, which calls Hide again
        DestroyWindow(w);
    }
}

} // namespace menu
