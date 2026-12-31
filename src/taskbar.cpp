#include "taskbar.h"

#include <gdiplus.h>
#include <shellscalingapi.h>

#include <algorithm>
#include <memory>
#include <vector>

#include "draw.h"
#include "log.h"
#include "text.h"
#include "widget.h"
#include <cmath>

using namespace Gdiplus;

namespace taskbar {

namespace {

const wchar_t kClass[] = L"PhevyBatteryTaskbar";
// The main monitor's taskbar and the one every other monitor gets. A test can point these at stand-ins.
#ifndef PHEVY_TRAY_CLASS
#define PHEVY_TRAY_CLASS L"Shell_TrayWnd"
#define PHEVY_TRAY2_CLASS L"Shell_SecondaryTrayWnd"
#endif
// The layout is followed through location-change events of the taskbars' own windows (instant, and no
// wake-ups while nothing moves); the timer is only a fallback for anything the events miss, and it notices a
// monitor being plugged in or out.
constexpr UINT kTickMs = 5000;

// One per taskbar.
struct Bar
{
    HWND tray = nullptr;
    bool primary = false;
    HWND wnd = nullptr;
    HWND rebar = nullptr;    // the task list band we narrowed (Windows 10)
    int rebarRight = 0;      // its right edge before we narrowed it (taskbar client coordinates)
    HWND watch[3] = {};      // windows whose moves re-place the widget: notification area or clock, task list, BatteryHub
    std::vector<std::pair<float, float>> spans; // each item's x range in the widget (pixels)
    float scale = 1;         // of its monitor
    SIZE painted{};
    int hoverIdx = -1;       // device under the mouse, -1 = none
    bool dirty = true;
};

HINSTANCE g_inst = nullptr;
HWND g_owner = nullptr;
UINT g_clickMsg = 0;
UINT g_hoverMsg = 0;
bool g_enabled = true;
bool g_allMonitors = true;
std::vector<std::unique_ptr<Bar>> g_bars;
Bar *g_active = nullptr;     // the widget last used: the panel and the hover card open next to it
std::vector<Item> g_items;
std::vector<std::pair<DWORD, HWINEVENTHOOK>> g_hooks; // one per taskbar thread
UINT_PTR g_timer = 0;
bool g_placing = false;
unsigned g_events = 0, g_matched = 0; // for the --log statistics


RECT ChildRect(HWND child, HWND parent)
{
    RECT r{};
    GetWindowRect(child, &r);
    MapWindowPoints(nullptr, parent, (POINT *)&r, 2);
    return r;
}

widget::Look g_look;

widget::Look CurrentLook(const Bar &bar)
{
    widget::Look l = g_look;
    l.light = widget::LightTaskbar();
    l.scale = bar.scale;
    return l;
}

// The taskbar's color under the widget, for blending text with ClearType: the median of the widget's second pixel
// row on screen (the widget is all but transparent there, and no item reaches it).
COLORREF TaskbarColor(HWND wnd, bool light)
{
    COLORREF fallback = light ? RGB(238, 238, 238) : RGB(16, 16, 16);
    RECT r;
    if (!wnd || !IsWindowVisible(wnd) || !GetWindowRect(wnd, &r) || r.right - r.left < 4 || r.bottom - r.top < 4)
        return fallback;
    const int w = r.right - r.left;
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -1;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    void *bits = nullptr;
    HDC screen = GetDC(nullptr);
    HDC mem = CreateCompatibleDC(screen);
    HBITMAP dib = CreateDIBSection(screen, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    COLORREF out = fallback;
    if (dib)
    {
        HGDIOBJ old = SelectObject(mem, dib);
        if (BitBlt(mem, 0, 0, w, 1, screen, r.left, r.top + 1, SRCCOPY))
        {
            GdiFlush();
            const DWORD *px = (const DWORD *)bits;
            std::vector<int> ch[3];
            for (int i = 0; i < w; ++i)
                for (int k = 0; k < 3; ++k) ch[k].push_back((px[i] >> (16 - 8 * k)) & 0xFF);
            int m[3];
            for (int k = 0; k < 3; ++k)
            {
                std::nth_element(ch[k].begin(), ch[k].begin() + w / 2, ch[k].end());
                m[k] = ch[k][w / 2];
            }
            out = RGB(m[0], m[1], m[2]);
        }
        SelectObject(mem, old);
        DeleteObject(dib);
    }
    DeleteDC(mem);
    ReleaseDC(nullptr, screen);
    return out;
}

void Paint(Bar &bar, int W, int H, const widget::Layout &layout)
{
    const widget::Look look = CurrentLook(bar);
    const COLORREF behind = TaskbarColor(bar.wnd, look.light);
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = W;
    bi.bmiHeader.biHeight = -H;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    void *bits = nullptr;
    HDC screen = GetDC(nullptr);
    HDC mem = CreateCompatibleDC(screen);
    HBITMAP dib = CreateDIBSection(screen, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    ReleaseDC(nullptr, screen);
    if (!dib)
    {
        DeleteDC(mem);
        return;
    }
    HGDIOBJ old = SelectObject(mem, dib);
    {
        Bitmap canvas(W, H, W * 4, PixelFormat32bppPARGB, (BYTE *)bits);
        Graphics g(&canvas);
        // Alpha 1 everywhere so the whole widget takes clicks.
        g.Clear(Color(1, 0, 0, 0));
        draw::LayeredTarget text(bits, W, H, behind, false); // grayscale, like the clock beside it
        widget::Draw(g, g_items, look, layout, (float)H, bar.hoverIdx);
    }
    POINT src{0, 0};
    SIZE size{W, H};
    BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    UpdateLayeredWindow(bar.wnd, nullptr, nullptr, &size, mem, &src, 0, &blend, ULW_ALPHA);
    SelectObject(mem, old);
    DeleteObject(dib);
    DeleteDC(mem);
    bar.painted = size;
    bar.dirty = false;
    // Drawing pulls in GDI+ pages that are not needed until the next change (minutes away): give them back.
    SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1);
}

void RestoreTaskList(Bar &bar)
{
    if (bar.rebar && IsWindow(bar.rebar))
    {
        HWND tray = GetParent(bar.rebar);
        RECT r = ChildRect(bar.rebar, tray);
        if (r.right < bar.rebarRight) MoveWindow(bar.rebar, r.left, r.top, bar.rebarRight - r.left, r.bottom - r.top, TRUE);
    }
    bar.rebar = nullptr;
}

void HideBar(Bar &bar)
{
    if (bar.wnd && IsWindowVisible(bar.wnd)) ShowWindow(bar.wnd, SW_HIDE);
    for (HWND &w : bar.watch) w = nullptr; // nothing to follow while hidden
    RestoreTaskList(bar);
}

void CreateWidget(Bar &bar)
{
    if (bar.wnd || !IsWindow(bar.tray)) return;
    bar.painted = SIZE{};
    bar.dirty = true;
    bar.rebar = nullptr;
    bar.wnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, kClass, L"Phevy Battery",
                              WS_CHILD | WS_CLIPSIBLINGS, 0, 0, 1, 1, bar.tray, nullptr, g_inst, nullptr);
    if (bar.wnd) SetWindowLongPtrW(bar.wnd, GWLP_USERDATA, (LONG_PTR)&bar);
}

// Puts the widget left of the notification area (on other monitors: left of the clock), and left of another
// battery widget that is already there, narrowing the task list to make room.
void Place(Bar &bar)
{
    HWND tray = bar.tray;
    if (!IsWindow(tray)) return;
    CreateWidget(bar);
    if (!bar.wnd || GetParent(bar.wnd) != tray) return;
    RECT tr;
    GetClientRect(tray, &tr);
    if (!g_enabled || g_items.empty() || tr.right < tr.bottom) // off, nothing to show, or vertical taskbar
    {
        HideBar(bar);
        return;
    }
    UINT dx = 96, dy = 96;
    if (FAILED(GetDpiForMonitor(MonitorFromWindow(tray, MONITOR_DEFAULTTONEAREST), MDT_EFFECTIVE_DPI, &dx, &dy))) dx = 96;
    if (dx / 96.0f != bar.scale)
    {
        bar.scale = dx / 96.0f;
        bar.dirty = true;
    }
    auto S = [&](float v) { return v * bar.scale; };

    HWND anchor = nullptr; // what the widget sits left of
    int right = 0;
    if (bar.primary)
    {
        anchor = FindWindowExW(tray, nullptr, L"TrayNotifyWnd", nullptr);
        if (!anchor)
        {
            HideBar(bar);
            return;
        }
        right = ChildRect(anchor, tray).left;
    }
    else
    {
        // Other monitors have no notification area. Windows 10 has a clock window there; Windows 11 draws its
        // clock inside the taskbar's XAML surface, so room is left for it by width.
        anchor = FindWindowExW(tray, nullptr, L"ClockButton", nullptr);
        const bool xaml = FindWindowExW(tray, nullptr, L"Windows.UI.Composition.DesktopWindowContentBridge", nullptr);
        if (anchor && IsWindowVisible(anchor)) right = ChildRect(anchor, tray).left;
        else right = tr.right - (int)S(xaml ? 110.0f : 8.0f);
    }
    HWND rebar = FindWindowExW(tray, nullptr, bar.primary ? L"ReBarWindow32" : L"WorkerW", nullptr);
    // BatteryHub's widget sits in the same spot: stay to its left instead of fighting over it.
    HWND other = FindWindowExW(tray, nullptr, L"WirelessBatteryWidget", nullptr);
    if (other && IsWindowVisible(other)) right = std::min<int>(right, ChildRect(other, tray).left);
    bar.watch[0] = anchor;
    bar.watch[1] = rebar;
    bar.watch[2] = other;

    widget::Layout ms = widget::Measure(g_items, CurrentLook(bar));
    bar.spans = ms.spans;
    int w = ms.width, h = tr.bottom - tr.top;
    int x = right - w;
    if (rebar)
    {
        RECT rr = ChildRect(rebar, tray);
        bar.rebar = rebar;
        bar.rebarRight = right; // where its right edge goes back to when the widget leaves
        if (rr.right != x && x - rr.left > S(120)) MoveWindow(rebar, rr.left, rr.top, x - rr.left, rr.bottom - rr.top, TRUE);
    }
    RECT cur = ChildRect(bar.wnd, tray);
    if (cur.left != x || cur.top != 0 || cur.right - cur.left != w || cur.bottom != h || !IsWindowVisible(bar.wnd))
    {
        Log("widget: place %s x=%d w=%d h=%d (was %ld..%ld)", bar.primary ? "main" : "other", x, w, h, cur.left, cur.right);
        SetWindowPos(bar.wnd, HWND_TOP, x, 0, w, h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    }
    if (bar.dirty || bar.painted.cx != w || bar.painted.cy != h) Paint(bar, w, h, ms);
}

void Unwatch()
{
    for (auto &h : g_hooks) UnhookWinEvent(h.second);
    g_hooks.clear();
}

void Refresh();

void CALLBACK OnLocationChange(HWINEVENTHOOK, DWORD, HWND hwnd, LONG idObject, LONG, DWORD, DWORD)
{
    ++g_events;
    if (idObject != OBJID_WINDOW || !hwnd) return;
    for (auto &bar : g_bars)
        for (HWND w : bar->watch)
            if (w && hwnd == w)
            {
                ++g_matched;
                if (g_placing) return;
                g_placing = true;
                Place(*bar);
                g_placing = false;
                return;
            }
}

// Location changes of the taskbars' threads, delivered to our message loop (no code runs in Explorer).
void Watch(HWND tray)
{
    DWORD pid = 0, tid = GetWindowThreadProcessId(tray, &pid);
    for (auto &h : g_hooks)
        if (h.first == tid) return;
    HWINEVENTHOOK hook = SetWinEventHook(EVENT_OBJECT_LOCATIONCHANGE, EVENT_OBJECT_LOCATIONCHANGE, nullptr,
                                         OnLocationChange, pid, tid, WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
    Log("widget: location hook %s", hook ? "on" : "FAILED");
    if (hook) g_hooks.push_back({tid, hook});
}

// The taskbars there are now.
std::vector<std::pair<HWND, bool>> Trays()
{
    std::vector<std::pair<HWND, bool>> out;
    if (HWND main = FindWindowW(PHEVY_TRAY_CLASS, nullptr)) out.push_back({main, true});
    if (g_allMonitors)
        for (HWND h = nullptr; (h = FindWindowExW(nullptr, h, PHEVY_TRAY2_CLASS, nullptr)) != nullptr;)
            out.push_back({h, false});
    return out;
}

void Remove(Bar &bar)
{
    if (g_active == &bar) g_active = nullptr;
    RestoreTaskList(bar);
    if (bar.wnd) DestroyWindow(bar.wnd);
    bar.wnd = nullptr;
}

void CALLBACK OnTick(HWND, UINT, UINT_PTR, DWORD)
{
    if (LogEnabled()) Log("widget: tick (location events so far: %u, relevant: %u)", g_events, g_matched);
    Refresh();
}

// Matches the widgets to the taskbars and places each.
void Refresh()
{
    if (g_placing || !g_inst) return;
    g_placing = true;
    const auto trays = Trays();
    for (size_t i = g_bars.size(); i-- > 0;)
    {
        bool there = false;
        for (const auto &t : trays) there = there || t.first == g_bars[i]->tray;
        if (there) continue;
        Remove(*g_bars[i]);
        g_bars.erase(g_bars.begin() + i);
    }
    for (const auto &t : trays)
    {
        bool have = false;
        for (const auto &b : g_bars) have = have || b->tray == t.first;
        if (have) continue;
        g_bars.push_back(std::make_unique<Bar>());
        g_bars.back()->tray = t.first;
        g_bars.back()->primary = t.second;
    }
    const bool shown = g_enabled && !g_items.empty();
    for (auto &b : g_bars)
    {
        Place(*b);
        if (shown && b->wnd) Watch(b->tray);
    }
    if (!shown) Unwatch();
    if (shown && !g_timer) g_timer = SetTimer(nullptr, 0, kTickMs, OnTick);
    else if (!shown && g_timer)
    {
        KillTimer(nullptr, g_timer);
        g_timer = 0;
    }
    g_placing = false;
}

void MarkDirty()
{
    for (auto &b : g_bars) b->dirty = true;
}

int ItemAt(const Bar &bar, int x)
{
    for (size_t i = 0; i < bar.spans.size(); ++i)
        if (x >= bar.spans[i].first && x < bar.spans[i].second) return (int)i;
    return -1;
}

void SetHover(Bar &bar, int idx)
{
    if (idx == bar.hoverIdx) return;
    Log("widget: hover %d -> %d", bar.hoverIdx, idx);
    bar.hoverIdx = idx;
    bar.dirty = true;
    if (idx >= 0) g_active = &bar;
    if (!g_placing)
    {
        g_placing = true;
        Place(bar);
        g_placing = false;
    }
    PostMessageW(g_owner, g_hoverMsg, (WPARAM)(INT_PTR)idx, 0);
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    Bar *bar = (Bar *)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    if (!bar) return DefWindowProcW(hwnd, msg, wp, lp);
    switch (msg)
    {
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_MOUSEMOVE:
    {
        int x = (short)LOWORD(lp);
        if (bar->hoverIdx < 0)
        {
            TRACKMOUSEEVENT tme{sizeof tme, TME_LEAVE, hwnd, 0};
            BOOL ok = TrackMouseEvent(&tme);
            Log("widget: mousemove x=%d item=%d spans=%d track=%d", x, ItemAt(*bar, x), (int)bar->spans.size(), (int)ok);
        }
        SetHover(*bar, ItemAt(*bar, x));
        return 0;
    }
    case WM_MOUSELEAVE:
        Log("widget: mouseleave");
        SetHover(*bar, -1);
        return 0;
    case WM_LBUTTONUP:
    case WM_RBUTTONUP:
        g_active = bar;
        PostMessageW(g_owner, g_clickMsg, msg == WM_RBUTTONUP, 0);
        return 0;
    case WM_DESTROY: // with its taskbar, or by us
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        bar->wnd = nullptr;
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace

bool Init(HINSTANCE inst, HWND owner, UINT clickMsg, UINT hoverMsg)
{
    g_hoverMsg = hoverMsg;
    g_inst = inst;
    g_owner = owner;
    g_clickMsg = clickMsg;
    WNDCLASSEXW wc{sizeof wc};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = kClass;
    return RegisterClassExW(&wc) != 0; // the widgets appear with the first items
}

void SetItems(const std::vector<Item> &items)
{
    if (LogEnabled())
        for (size_t i = 0; i < items.size(); ++i)
            Log("widget: item %d kind=%s %d%% charging=%d asleep=%d", (int)i, items[i].kind.c_str(), items[i].percent,
                (int)items[i].charging, (int)items[i].asleep);
    bool same = items.size() == g_items.size();
    for (size_t i = 0; same && i < items.size(); ++i)
        same = items[i].kind == g_items[i].kind && items[i].percent == g_items[i].percent &&
               items[i].charging == g_items[i].charging && items[i].asleep == g_items[i].asleep && items[i].off == g_items[i].off;
    if (!same) MarkDirty();
    g_items = items;
    for (auto &b : g_bars)
        if (b->hoverIdx >= (int)items.size()) b->hoverIdx = -1;
    Refresh();
}

void SetLook(widget::Style style, bool badge)
{
    if (g_look.style == style && g_look.badge == badge) return;
    g_look.style = style;
    g_look.badge = badge;
    MarkDirty();
    Refresh();
}

void SetAllMonitors(bool on)
{
    if (g_allMonitors == on) return;
    g_allMonitors = on;
    Refresh();
}

void SetEnabled(bool on)
{
    g_enabled = on;
    MarkDirty();
    Refresh();
}

void OnTaskbarCreated()
{
    Unwatch(); // the new taskbars live on other threads
    g_active = nullptr;
    for (auto &b : g_bars)
    {
        b->rebar = nullptr; // belonged to the old taskbar
        Remove(*b);
    }
    g_bars.clear();
    Refresh();
}

void Shutdown()
{
    Unwatch();
    if (g_timer) KillTimer(nullptr, g_timer);
    g_timer = 0;
    for (auto &b : g_bars) Remove(*b);
    g_bars.clear();
}

RECT ItemScreenRect(int idx)
{
    RECT r = ScreenRect();
    if (IsRectEmpty(&r)) return r;
    const Bar *bar = g_active ? g_active : g_bars.front().get();
    if (idx < 0 || idx >= (int)bar->spans.size()) return r;
    LONG left = r.left;
    r.left = left + (LONG)bar->spans[idx].first;
    r.right = left + (LONG)bar->spans[idx].second;
    return r;
}

RECT ScreenRect()
{
    RECT r{};
    const Bar *bar = g_active ? g_active : g_bars.empty() ? nullptr : g_bars.front().get();
    if (bar && bar->wnd && IsWindowVisible(bar->wnd)) GetWindowRect(bar->wnd, &r);
    return r;
}

} // namespace taskbar
