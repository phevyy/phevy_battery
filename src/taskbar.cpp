#include "taskbar.h"

#include <gdiplus.h>
#include <shellscalingapi.h>

#include <algorithm>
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
constexpr UINT_PTR kTimer = 1;
// The layout is followed through location-change events of the taskbar's own windows (instant, and no
// wake-ups while nothing moves); the timer is only a fallback for anything the events miss.
constexpr UINT kTickMs = 5000;

HINSTANCE g_inst = nullptr;
HWND g_owner = nullptr;
UINT g_clickMsg = 0;
UINT g_hoverMsg = 0;
HWND g_wnd = nullptr;
bool g_enabled = true;
int g_hoverIdx = -1;      // device under the mouse, -1 = none
bool g_dirty = true;
std::vector<Item> g_items;
std::vector<std::pair<float, float>> g_spans; // each item's x range in the widget (pixels)
float g_scale = 1;
SIZE g_painted{};
HWND g_rebar = nullptr;   // the task list band we narrowed (Windows 10)
HWINEVENTHOOK g_hook = nullptr;
HWND g_watch[3] = {};     // windows whose moves re-place the widget: notification area, task list, BatteryHub
bool g_placing = false;
unsigned g_events = 0, g_matched = 0; // for the --log statistics
int g_rebarRight = 0;     // its right edge before we narrowed it (taskbar client coordinates)

float S(float v) { return v * g_scale; }

HWND Tray() { return FindWindowW(L"Shell_TrayWnd", nullptr); }

RECT ChildRect(HWND child, HWND parent)
{
    RECT r{};
    GetWindowRect(child, &r);
    MapWindowPoints(nullptr, parent, (POINT *)&r, 2);
    return r;
}

widget::Look g_look;

widget::Look CurrentLook()
{
    widget::Look l = g_look;
    l.light = widget::LightTaskbar();
    l.scale = g_scale;
    return l;
}

// The taskbar's color under the widget, for blending text with ClearType: the median of the widget's second pixel
// row on screen (the widget is all but transparent there, and no item reaches it).
COLORREF TaskbarColor(bool light)
{
    COLORREF fallback = light ? RGB(238, 238, 238) : RGB(16, 16, 16);
    RECT r;
    if (!g_wnd || !IsWindowVisible(g_wnd) || !GetWindowRect(g_wnd, &r) || r.right - r.left < 4 || r.bottom - r.top < 4)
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

void Paint(int W, int H, const widget::Layout &layout)
{
    const widget::Look look = CurrentLook();
    const COLORREF behind = TaskbarColor(look.light);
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
        widget::Draw(g, g_items, look, layout, (float)H, g_hoverIdx);
    }
    POINT src{0, 0};
    SIZE size{W, H};
    BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    UpdateLayeredWindow(g_wnd, nullptr, nullptr, &size, mem, &src, 0, &blend, ULW_ALPHA);
    SelectObject(mem, old);
    DeleteObject(dib);
    DeleteDC(mem);
    g_painted = size;
    g_dirty = false;
    // Drawing pulls in GDI+ pages that are not needed until the next change (minutes away): give them back.
    SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1);
}

void RestoreTaskList()
{
    if (g_rebar && IsWindow(g_rebar))
    {
        HWND tray = GetParent(g_rebar);
        RECT r = ChildRect(g_rebar, tray);
        if (r.right < g_rebarRight) MoveWindow(g_rebar, r.left, r.top, g_rebarRight - r.left, r.bottom - r.top, TRUE);
    }
    g_rebar = nullptr;
}

void Unwatch();

void HideWidget()
{
    if (g_wnd && IsWindowVisible(g_wnd)) ShowWindow(g_wnd, SW_HIDE);
    if (g_wnd) KillTimer(g_wnd, kTimer);
    Unwatch(); // nothing to follow while hidden
    RestoreTaskList();
}

// Puts the widget left of the notification area (and of another battery widget that is already there),
// narrowing the task list to make room.
void Watch(HWND tray);

void Place()
{
    if (g_placing) return;
    g_placing = true;
    struct Done { ~Done() { g_placing = false; } } done;
    HWND tray = Tray();
    if (!g_wnd || !tray || GetParent(g_wnd) != tray) return;
    RECT tr;
    GetClientRect(tray, &tr);
    if (!g_enabled || g_items.empty() || tr.right < tr.bottom) // off, nothing to show, or vertical taskbar
    {
        HideWidget();
        return;
    }
    UINT dx = 96, dy = 96;
    if (FAILED(GetDpiForMonitor(MonitorFromWindow(tray, MONITOR_DEFAULTTOPRIMARY), MDT_EFFECTIVE_DPI, &dx, &dy))) dx = 96;
    if (dx / 96.0f != g_scale)
    {
        g_scale = dx / 96.0f;
        g_dirty = true;
    }

    HWND notify = FindWindowExW(tray, nullptr, L"TrayNotifyWnd", nullptr);
    HWND rebar = FindWindowExW(tray, nullptr, L"ReBarWindow32", nullptr);
    if (!notify)
    {
        HideWidget();
        return;
    }
    int right = ChildRect(notify, tray).left;
    // BatteryHub's widget sits in the same spot: stay to its left instead of fighting over it.
    HWND other = FindWindowExW(tray, nullptr, L"WirelessBatteryWidget", nullptr);
    if (other && IsWindowVisible(other)) right = std::min<int>(right, ChildRect(other, tray).left);
    g_watch[0] = notify;
    g_watch[1] = rebar;
    g_watch[2] = other;
    Watch(tray);

    widget::Layout ms = widget::Measure(g_items, CurrentLook());
    g_spans = ms.spans;
    int w = ms.width, h = tr.bottom - tr.top;
    int x = right - w;
    if (rebar)
    {
        RECT rr = ChildRect(rebar, tray);
        g_rebar = rebar;
        g_rebarRight = right; // where its right edge goes back to when the widget leaves
        if (rr.right != x && x - rr.left > S(120)) MoveWindow(rebar, rr.left, rr.top, x - rr.left, rr.bottom - rr.top, TRUE);
    }
    RECT cur = ChildRect(g_wnd, tray);
    if (cur.left != x || cur.top != 0 || cur.right - cur.left != w || cur.bottom != h || !IsWindowVisible(g_wnd))
    {
        Log("widget: place x=%d w=%d h=%d (was %ld..%ld)", x, w, h, cur.left, cur.right);
        SetWindowPos(g_wnd, HWND_TOP, x, 0, w, h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    }
    if (g_dirty || g_painted.cx != w || g_painted.cy != h) Paint(w, h, ms);
    SetTimer(g_wnd, kTimer, kTickMs, nullptr);
}

void CALLBACK OnLocationChange(HWINEVENTHOOK, DWORD, HWND hwnd, LONG idObject, LONG, DWORD, DWORD)
{
    ++g_events;
    if (idObject != OBJID_WINDOW || !hwnd) return;
    for (HWND w : g_watch)
        if (w && hwnd == w)
        {
            ++g_matched;
            Place();
            return;
        }
}

// Location changes of the taskbar's thread, delivered to our message loop (no code runs in Explorer).
void Watch(HWND tray)
{
    if (g_hook) return;
    DWORD pid = 0, tid = GetWindowThreadProcessId(tray, &pid);
    g_hook = SetWinEventHook(EVENT_OBJECT_LOCATIONCHANGE, EVENT_OBJECT_LOCATIONCHANGE, nullptr, OnLocationChange, pid,
                             tid, WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
    Log("widget: location hook %s", g_hook ? "on" : "FAILED");
}

void Unwatch()
{
    if (g_hook) UnhookWinEvent(g_hook);
    g_hook = nullptr;
    for (HWND &w : g_watch) w = nullptr;
}

int ItemAt(int x)
{
    for (size_t i = 0; i < g_spans.size(); ++i)
        if (x >= g_spans[i].first && x < g_spans[i].second) return (int)i;
    return -1;
}

void SetHover(int idx)
{
    if (idx == g_hoverIdx) return;
    Log("widget: hover %d -> %d", g_hoverIdx, idx);
    g_hoverIdx = idx;
    g_dirty = true;
    Place();
    PostMessageW(g_owner, g_hoverMsg, (WPARAM)(INT_PTR)idx, 0);
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg)
    {
    case WM_TIMER:
        if (LogEnabled()) Log("widget: tick (location events so far: %u, relevant: %u)", g_events, g_matched);
        Place();
        return 0;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_MOUSEMOVE:
    {
        int x = (short)LOWORD(lp);
        if (g_hoverIdx < 0)
        {
            TRACKMOUSEEVENT tme{sizeof tme, TME_LEAVE, hwnd, 0};
            BOOL ok = TrackMouseEvent(&tme);
            Log("widget: mousemove x=%d item=%d spans=%d track=%d", x, ItemAt(x), (int)g_spans.size(), (int)ok);
        }
        SetHover(ItemAt(x));
        return 0;
    }
    case WM_MOUSELEAVE:
        Log("widget: mouseleave");
        SetHover(-1);
        return 0;
    case WM_LBUTTONUP: PostMessageW(g_owner, g_clickMsg, 0, 0); return 0;
    case WM_RBUTTONUP: PostMessageW(g_owner, g_clickMsg, 1, 0); return 0;
    case WM_DESTROY:
        if (hwnd == g_wnd)
        {
            g_wnd = nullptr;
        }
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void CreateWidget()
{
    HWND tray = Tray();
    if (!tray || g_wnd) return;
    g_painted = SIZE{};
    g_dirty = true;
    g_rebar = nullptr;
    g_wnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, kClass, L"Phevy Battery",
                            WS_CHILD | WS_CLIPSIBLINGS, 0, 0, 1, 1, tray, nullptr, g_inst, nullptr);
    if (!g_wnd) return;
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
    if (!RegisterClassExW(&wc)) return false;
    CreateWidget();
    return true;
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
    if (!same) g_dirty = true;
    g_items = items;
    if (g_hoverIdx >= (int)items.size()) g_hoverIdx = -1;
    if (!g_wnd) CreateWidget();
    if (!same || !g_wnd || !IsWindowVisible(g_wnd)) Place();
}

void SetLook(widget::Style style, bool badge)
{
    if (g_look.style == style && g_look.badge == badge) return;
    g_look.style = style;
    g_look.badge = badge;
    g_dirty = true;
    if (g_wnd) Place();
}

void SetEnabled(bool on)
{
    g_enabled = on;
    g_dirty = true;
    if (!g_wnd) CreateWidget();
    Place();
    if (!on) HideWidget();
}

void OnTaskbarCreated()
{
    if (g_wnd && !IsWindow(g_wnd)) g_wnd = nullptr;
    if (g_wnd && GetParent(g_wnd) != Tray())
    {
        DestroyWindow(g_wnd);
        g_wnd = nullptr;
    }
    g_rebar = nullptr;
    Unwatch(); // the new taskbar lives on another thread
    CreateWidget();
    g_dirty = true;
    Place();
}

void Shutdown()
{
    Unwatch();
    RestoreTaskList();
    if (g_wnd) DestroyWindow(g_wnd);
    g_wnd = nullptr;
}

RECT ItemScreenRect(int idx)
{
    RECT r = ScreenRect();
    if (IsRectEmpty(&r) || idx < 0 || idx >= (int)g_spans.size()) return r;
    LONG left = r.left;
    r.left = left + (LONG)g_spans[idx].first;
    r.right = left + (LONG)g_spans[idx].second;
    return r;
}

RECT ScreenRect()
{
    RECT r{};
    if (g_wnd && IsWindowVisible(g_wnd)) GetWindowRect(g_wnd, &r);
    return r;
}

} // namespace taskbar
