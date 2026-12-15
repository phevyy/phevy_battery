#include "taskbar.h"

#include <gdiplus.h>
#include <shellscalingapi.h>

#include <algorithm>

#include "log.h"
#include "text.h"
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

bool LightTaskbar()
{
    DWORD light = 0, size = sizeof light;
    RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                 L"SystemUsesLightTheme", RRF_RT_REG_DWORD, nullptr, &light, &size);
    return light != 0;
}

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

// Layout of one item, in pixels.
struct Metrics
{
    float pad, icon, gap, bolt, spacing;
};
Metrics M() { return {S(5), S(16), S(5), S(13), S(2)}; }

struct Measured
{
    std::vector<float> textW;
    std::vector<std::pair<float, float>> spans;
    int width = 0;
};

Measured Measure()
{
    Measured m;
    Bitmap tmp(1, 1, PixelFormat32bppPARGB);
    Graphics g(&tmp);
    FontFamily fam(L"Segoe UI");
    Font font(&fam, S(12), FontStyleRegular, UnitPixel);
    StringFormat fmt(StringFormat::GenericTypographic());
    fmt.SetFormatFlags(StringFormatFlagsNoWrap | StringFormatFlagsMeasureTrailingSpaces);
    Metrics mt = M();
    float w = 0;
    for (size_t i = 0; i < g_items.size(); ++i)
    {
        RectF box;
        std::wstring s = Label(g_items[i]);
        g.MeasureString(s.c_str(), -1, &font, PointF(0, 0), &fmt, &box);
        m.textW.push_back(std::ceil(box.Width));
        if (i) w += mt.spacing;
        float start = w;
        w += mt.pad + mt.icon + mt.gap + m.textW.back() + (g_items[i].charging ? mt.bolt : 0) + mt.pad;
        m.spans.push_back({start, w});
    }
    m.width = (int)std::ceil(w);
    return m;
}

void Paint(int W, int H, const Measured &ms)
{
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
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit); // ClearType needs an opaque background
        bool light = LightTaskbar();
        Color fg = light ? Color(255, 20, 20, 20) : Color(255, 255, 255, 255);
        Color track = light ? Color(70, 0, 0, 0) : Color(80, 255, 255, 255);
        // Same scale as the panel and the hover card: amber at 40% or less, red at 20% or less. Red also
        // colors the number (it needs attention); amber only the bar, so the taskbar stays calm.
        Color red = light ? Color(255, 212, 40, 40) : Color(255, 242, 80, 76);
        Color amber = light ? Color(255, 196, 120, 0) : Color(255, 245, 184, 61);
        Color blue = light ? Color(255, 0, 103, 192) : Color(255, 76, 166, 255);
        // Alpha 1 everywhere so the whole widget takes clicks; a light wash on the hovered device like a
        // taskbar button.
        g.Clear(Color(1, 0, 0, 0));
        if (g_hoverIdx >= 0 && g_hoverIdx < (int)ms.spans.size())
        {
            const auto &sp = ms.spans[g_hoverIdx];
            GraphicsPath path;
            RectF r(sp.first, S(3), sp.second - sp.first, H - S(6));
            float d = S(6);
            path.AddArc(r.X, r.Y, d, d, 180, 90);
            path.AddArc(r.X + r.Width - d, r.Y, d, d, 270, 90);
            path.AddArc(r.X + r.Width - d, r.Y + r.Height - d, d, d, 0, 90);
            path.AddArc(r.X, r.Y + r.Height - d, d, d, 90, 90);
            path.CloseFigure();
            SolidBrush wash(light ? Color(28, 0, 0, 0) : Color(26, 255, 255, 255));
            g.FillPath(&wash, &path);
        }

        FontFamily ui(L"Segoe UI"), icons(L"Segoe MDL2 Assets");
        Font font(&ui, S(12), FontStyleRegular, UnitPixel);
        Font glyph(&icons, S(16), FontStyleRegular, UnitPixel);
        Font bolt(&icons, S(10), FontStyleRegular, UnitPixel);
        StringFormat fmt(StringFormat::GenericTypographic());
        fmt.SetFormatFlags(StringFormatFlagsNoWrap | StringFormatFlagsMeasureTrailingSpaces);
        fmt.SetLineAlignment(StringAlignmentCenter);
        StringFormat center(StringFormat::GenericTypographic());
        center.SetAlignment(StringAlignmentCenter);
        center.SetLineAlignment(StringAlignmentCenter);

        Metrics mt = M();
        float x = 0, cy = H / 2.0f;
        for (size_t i = 0; i < g_items.size(); ++i)
        {
            const Item &it = g_items[i];
            BYTE a = it.asleep ? 130 : 255;
            Color c(a, fg.GetR(), fg.GetG(), fg.GetB());
            bool low = it.percent >= 0 && it.percent <= 20 && !it.charging;
            bool mid = it.percent > 20 && it.percent <= 40 && !it.charging;
            x = ms.spans[i].first + mt.pad;
            SolidBrush brush(c);
            g.DrawString(Glyph(it.kind), -1, &glyph, RectF(x, cy - S(10), mt.icon, S(20)), &center, &brush);
            x += mt.icon + mt.gap;

            float tw = ms.textW[i];
            SolidBrush textBrush(low ? Color(a, red.GetR(), red.GetG(), red.GetB()) : c);
            std::wstring label = Label(it);
            g.DrawString(label.c_str(), -1, &font, RectF(x, cy - S(11), tw + S(2), S(16)), &fmt, &textBrush);
            // Level bar under the number.
            float by = cy + S(6), bh = std::max(2.0f, S(2));
            SolidBrush trackBrush(track);
            g.FillRectangle(&trackBrush, x, by, tw, bh);
            if (it.percent > 0)
            {
                Color bc = it.charging ? blue : low ? red : mid ? amber : c;
                if (it.asleep) bc = Color(130, bc.GetR(), bc.GetG(), bc.GetB());
                SolidBrush fill(bc);
                g.FillRectangle(&fill, x, by, std::max(bh, tw * it.percent / 100.0f), bh);
            }
            x += tw;
            if (it.charging)
            {
                SolidBrush b(blue);
                g.DrawString(L"", -1, &bolt, RectF(x + S(3), cy - S(9), mt.bolt - S(3), S(12)), &center, &b);
                x += mt.bolt;
            }
        }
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

    Measured ms = Measure();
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
               items[i].charging == g_items[i].charging && items[i].asleep == g_items[i].asleep;
    if (!same) g_dirty = true;
    g_items = items;
    if (g_hoverIdx >= (int)items.size()) g_hoverIdx = -1;
    if (!g_wnd) CreateWidget();
    if (!same || !g_wnd || !IsWindowVisible(g_wnd)) Place();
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
