#include "settings.h"

#include <dwmapi.h>
#include <gdiplus.h>
#include <commctrl.h>
#include <shellapi.h>
#include <shellscalingapi.h>

#include <algorithm>
#include <cmath>
#include <map>

#include "draw.h"
#include "widget.h"
#include "text.h"
#include "version.h"

using namespace Gdiplus;
using namespace draw;

namespace settings {

// ---- storage ------------------------------------------------------------------------------------------

namespace {

const wchar_t kKey[] = L"Software\\PhevyBattery";
const wchar_t kHiddenKey[] = L"Software\\PhevyBattery\\HiddenOnTaskbar";
const wchar_t kRunKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
const wchar_t kRunValue[] = L"PhevyBattery";
const wchar_t kNamesKey[] = L"Software\\PhevyBattery\\Names";
const wchar_t kMutedKey[] = L"Software\\PhevyBattery\\Muted";
const wchar_t kLowKey[] = L"Software\\PhevyBattery\\LowPercent";
const wchar_t kPinKey[] = L"Software\\PhevyBattery\\Pinned";

const int kMinuteSteps[] = {15, 30, 45, 60, 90, 120, 180};
const int kPollChoices[] = {2, 5, 10, 15};

DWORD GetDw(const wchar_t *name, DWORD def)
{
    DWORD v = def, size = sizeof v;
    if (RegGetValueW(HKEY_CURRENT_USER, kKey, name, RRF_RT_REG_DWORD, nullptr, &v, &size) != ERROR_SUCCESS) return def;
    return v;
}

void SetDw(const wchar_t *name, DWORD v) { RegSetKeyValueW(HKEY_CURRENT_USER, kKey, name, REG_DWORD, &v, sizeof v); }

DWORD DeviceDw(const wchar_t *sub, const std::string &key)
{
    DWORD v = 0, size = sizeof v;
    RegGetValueW(HKEY_CURRENT_USER, sub, Widen(key).c_str(), RRF_RT_REG_DWORD, nullptr, &v, &size);
    return v;
}

void SetDeviceDw(const wchar_t *sub, const std::string &key, DWORD v)
{
    if (v) RegSetKeyValueW(HKEY_CURRENT_USER, sub, Widen(key).c_str(), REG_DWORD, &v, sizeof v);
    else RegDeleteKeyValueW(HKEY_CURRENT_USER, sub, Widen(key).c_str());
}

bool AutostartOn()
{
    wchar_t buf[MAX_PATH * 2];
    DWORD size = sizeof buf;
    return RegGetValueW(HKEY_CURRENT_USER, kRunKey, kRunValue, RRF_RT_REG_SZ, nullptr, buf, &size) == ERROR_SUCCESS;
}

void SetAutostart(bool on)
{
    if (on)
    {
        wchar_t exe[MAX_PATH];
        GetModuleFileNameW(nullptr, exe, MAX_PATH);
        std::wstring cmd = L"\"" + std::wstring(exe) + L"\" --startup";
        RegSetKeyValueW(HKEY_CURRENT_USER, kRunKey, kRunValue, REG_SZ, cmd.c_str(),
                        (DWORD)((cmd.size() + 1) * sizeof(wchar_t)));
    }
    else RegDeleteKeyValueW(HKEY_CURRENT_USER, kRunKey, kRunValue);
}

} // namespace

Values Load()
{
    Values v;
    v.language = std::clamp((int)GetDw(L"Language", 0), 0, 2);
    bool turkish = v.language == 1 || (v.language == 0 && SystemLanguage() == Lang::Tr);
    v.autostart = AutostartOn();
    v.notify = GetDw(L"Notify", 1) != 0;
    v.taskbar = GetDw(L"Taskbar", 1) != 0;
    v.allMonitors = GetDw(L"AllMonitors", 1) != 0;
    v.percentFirst = GetDw(L"PercentFirst", turkish ? 1 : 0) != 0;
    v.lowPercent = std::clamp((int)GetDw(L"LowPercent", 15), 5, 50);
    v.lowMinutes = std::clamp((int)GetDw(L"LowMinutes", 60), 15, 180);
    v.limit80 = GetDw(L"Limit80", 0) != 0;
    v.pollMinutes = std::clamp((int)GetDw(L"PollMinutes", 5), 2, 15);
    v.widgetStyle = std::clamp((int)GetDw(L"WidgetStyle", 0), 0, 3);
    v.connBadge = GetDw(L"ConnBadge", 1) != 0;
    v.autoUpdate = GetDw(L"AutoUpdate", 1) != 0;
    v.theme = std::clamp((int)GetDw(L"Theme", 0), 0, 2);
    v.trayStyle = std::clamp((int)GetDw(L"TrayStyle", 0), 0, 1);
    v.alertLow = GetDw(L"AlertLow", 1) != 0;
    v.alertFull = GetDw(L"AlertFull", 1) != 0;
    v.repeatMinutes = std::clamp((int)GetDw(L"RepeatMinutes", 0), 0, 60);
    v.sound = GetDw(L"Sound", 1) != 0;
    return v;
}

void Save(const Values &v)
{
    if (v.autostart != AutostartOn()) SetAutostart(v.autostart);
    SetDw(L"Language", v.language);
    SetDw(L"Notify", v.notify);
    SetDw(L"Taskbar", v.taskbar);
    SetDw(L"AllMonitors", v.allMonitors);
    SetDw(L"PercentFirst", v.percentFirst);
    SetDw(L"LowPercent", v.lowPercent);
    SetDw(L"LowMinutes", v.lowMinutes);
    SetDw(L"Limit80", v.limit80);
    SetDw(L"PollMinutes", v.pollMinutes);
    SetDw(L"WidgetStyle", v.widgetStyle);
    SetDw(L"ConnBadge", v.connBadge);
    SetDw(L"AutoUpdate", v.autoUpdate);
    SetDw(L"Theme", v.theme);
    SetDw(L"TrayStyle", v.trayStyle);
    SetDw(L"AlertLow", v.alertLow);
    SetDw(L"AlertFull", v.alertFull);
    SetDw(L"RepeatMinutes", v.repeatMinutes);
    SetDw(L"Sound", v.sound);
}

bool HiddenOnTaskbar(const std::string &key)
{
    DWORD v = 0, size = sizeof v;
    return RegGetValueW(HKEY_CURRENT_USER, kHiddenKey, Widen(key).c_str(), RRF_RT_REG_DWORD, nullptr, &v, &size) ==
               ERROR_SUCCESS &&
           v != 0;
}

void SetHiddenOnTaskbar(const std::string &key, bool hidden)
{
    if (hidden)
    {
        DWORD one = 1;
        RegSetKeyValueW(HKEY_CURRENT_USER, kHiddenKey, Widen(key).c_str(), REG_DWORD, &one, sizeof one);
    }
    else RegDeleteKeyValueW(HKEY_CURRENT_USER, kHiddenKey, Widen(key).c_str());
}

// Per-device values are stored as registry values named after the device key (keys may hold '\').
std::wstring DeviceName(const std::string &key)
{
    wchar_t buf[64] = L"";
    DWORD size = sizeof buf;
    if (RegGetValueW(HKEY_CURRENT_USER, kNamesKey, Widen(key).c_str(), RRF_RT_REG_SZ, nullptr, buf, &size) !=
        ERROR_SUCCESS)
        return L"";
    return buf;
}

void SetDeviceName(const std::string &key, const std::wstring &name)
{
    if (name.empty()) RegDeleteKeyValueW(HKEY_CURRENT_USER, kNamesKey, Widen(key).c_str());
    else
        RegSetKeyValueW(HKEY_CURRENT_USER, kNamesKey, Widen(key).c_str(), REG_SZ, name.c_str(),
                        (DWORD)((name.size() + 1) * sizeof(wchar_t)));
}

bool Pinned(const std::string &key) { return DeviceDw(kPinKey, key) != 0; }
void SetPinned(const std::string &key, bool pinned) { SetDeviceDw(kPinKey, key, pinned); }
bool Muted(const std::string &key) { return DeviceDw(kMutedKey, key) != 0; }
void SetMuted(const std::string &key, bool muted) { SetDeviceDw(kMutedKey, key, muted); }
int DeviceLowPercent(const std::string &key) { return std::min((int)DeviceDw(kLowKey, key), 50); }
void SetDeviceLowPercent(const std::string &key, int percent) { SetDeviceDw(kLowKey, key, percent); }

// ---- window -------------------------------------------------------------------------------------------

namespace {

const wchar_t kClass[] = L"PhevyBatterySettings";
// Layout in DIPs: the pages on the left, the chosen page (scrolling) on the right.
// A header with the devices' levels, tabs under it, then the chosen page, which scrolls.
constexpr float kWidth = 720, kHeight = 680, kSide = 0, kPad = 24, kRowH = 62, kRadius = 16;
constexpr float kHeaderH = 128, kTabsH = 62, kTop = kHeaderH + kTabsH;

enum Page { kGeneral, kAppearance, kDevices, kAlerts, kAbout, kPages };

enum Act
{
    kActNone,
    kActPage,       // arg = Page
    kActLanguage,   // arg 0 = automatic, 1 = Turkish, 2 = English
    kActAutostart,
    kActNotify,
    kActTaskbar,
    kActAllMonitors,
    kActPercent,    // arg 0 = "%50", 1 = "50%"
    kActStyle,      // arg = widget::Style
    kActBadge,
    kActAutoUpdate,
    kActLowPercent, // arg -1 / +1
    kActLowMinutes, // arg -1 / +1
    kActLimit80,
    kActPoll,       // arg = index in kPollChoices
    kActTheme,      // arg 0..2
    kActTray,       // arg 0..1
    kActAlertLow,
    kActAlertFull,
    kActRepeat,     // arg = index in kRepeatChoices
    kActSound,
    kActReset,
    kActRequest,    // arg = settings::Request
    kActRepo,
    kActExpand,     // the rest: arg = index in g_devices (the low stepper: index * 2 + up)
    kActShow,
    kActMute,
    kActPin,
    kActDevLow,
    kActName,       // the name box
};

const int kRepeatChoices[] = {0, 15, 30, 60};

struct Hot
{
    RectF r;
    Act act;
    int arg;
};

HINSTANCE g_inst = nullptr;
HWND g_owner = nullptr, g_wnd = nullptr, g_edit = nullptr;
HFONT g_editFont = nullptr;
HBRUSH g_editBrush = nullptr;
UINT g_changedMsg = 0;
std::vector<Device> g_devices;
int64_t g_now = 0;
float g_scale = 1;
float g_scroll = 0, g_contentH = 0;
RECT g_editRect{}; // where the name box goes, from the last paint
// Motion: values that glide to their target. Frames follow the screen's refresh, only while something moves.
std::map<int, float> g_anim;
float g_scrollTarget = 0, g_step = 0.3f;
bool g_moving = false, g_motion = true;
int g_page = kGeneral;
std::string g_expanded; // key of the device whose options are open
std::string g_editKey;  // ... and whose name the edit box holds
std::vector<Hot> g_hot;
int g_hover = -1, g_pressed = -1;
Act g_hoverAct = kActNone;
int g_hoverArg = 0;

// The header and the page are drawn once and then only copied, so scrolling and page changes cost next to nothing.
struct Layer
{
    HDC dc = nullptr;
    HBITMAP bmp = nullptr;
    HGDIOBJ old = nullptr;
    int w = 0, h = 0;
    // True if the bitmap was (re)made and holds nothing yet.
    bool Ensure(HDC like, int width, int height)
    {
        if (dc && w == width && h == height) return false;
        Free();
        dc = CreateCompatibleDC(like);
        bmp = CreateBackBuffer(width, height);
        old = SelectObject(dc, bmp);
        w = width;
        h = height;
        return true;
    }
    void Free()
    {
        if (!dc) return;
        SelectObject(dc, old);
        DeleteObject(bmp);
        DeleteDC(dc);
        dc = nullptr;
        bmp = nullptr;
        w = h = 0;
    }
};
Layer g_frame, g_header, g_pageLayer;
std::vector<Hot> g_pageHot; // in page coordinates (before scrolling)
RECT g_pageEdit{};          // the name box, likewise
bool g_dirty = true, g_pageDirty = false, g_headerMoving = false, g_pageMoving = false;

// Something shown on the header or the page changed: draw them again.
void Redraw()
{
    g_dirty = true;
    InvalidateRect(g_wnd, nullptr, FALSE);
}
Act g_focusAct = kActNone; // keyboard focus
int g_focusArg = 0;

float S(float v) { return v * g_scale; }

// The current value of animation `key`, one step closer to `target`. New keys start at `from`.
float Glide(int key, float target, float from)
{
    auto it = g_anim.find(key);
    if (it == g_anim.end()) it = g_anim.emplace(key, g_motion ? from : target).first;
    float &v = it->second;
    v += (target - v) * (g_motion ? g_step : 1.0f);
    if (std::fabs(target - v) < 0.004f * std::max(1.0f, std::fabs(target))) v = target;
    else g_moving = true;
    return v;
}
float Glide(int key, float target) { return Glide(key, target, target); }

Color Mix(const Color &a, const Color &b, float k)
{
    auto m = [&](int x, int y) { return (BYTE)std::lround(x + (y - x) * std::clamp(k, 0.0f, 1.0f)); };
    return Color(m(a.GetA(), b.GetA()), m(a.GetR(), b.GetR()), m(a.GetG(), b.GetG()), m(a.GetB(), b.GetB()));
}

void FillAccent(Graphics &g, const Theme &t, const RectF &r, float radius)
{
    LinearGradientBrush brush(RectF(r.X - 1, r.Y, r.Width + 2, r.Height), t.accent, t.accent2, LinearGradientModeHorizontal);
    GraphicsPath p;
    RoundRectPath(p, r, std::min(radius, r.Height / 2));
    g.FillPath(&brush, &p);
}

void UpdateScale()
{
    HMONITOR mon = MonitorFromWindow(g_wnd, MONITOR_DEFAULTTONEAREST);
    UINT dx = 96, dy = 96;
    if (FAILED(GetDpiForMonitor(mon, MDT_EFFECTIVE_DPI, &dx, &dy))) dx = 96;
    g_scale = dx / 96.0f;
}

void ApplyTitleBarTheme()
{
    BOOL dark = CurrentTheme().bg.GetR() < 128;
    DwmSetWindowAttribute(g_wnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof dark);
}

// ---- drawing helpers ----

struct Ctx
{
    Graphics &g;
    const Theme &t;
    const Fonts &f;
    float x, w; // card content area
};

void AddHot(const RectF &r, Act act, int arg = 0) { g_hot.push_back({r, act, arg}); }

bool IsHover(Act act, int arg) { return g_hoverAct == act && g_hoverArg == arg; }

void Toggle(Ctx &c, float right, float cy, bool on, Act act, int arg = 0, float rowH = kRowH)
{
    RectF r(right - S(46), cy - S(13), S(46), S(26));
    const float k = Glide(1000 + act * 100 + arg, on ? 1.0f : 0.0f);
    FillRound(c.g, r, S(13), IsHover(act, arg) ? Mix(c.t.track, c.t.sub, 0.18f) : c.t.track);
    if (k > 0.01f)
    {
        LinearGradientBrush brush(RectF(r.X - 1, r.Y, r.Width + 2, r.Height), WithAlpha(c.t.accent, (BYTE)(255 * k)),
                                  WithAlpha(c.t.accent2, (BYTE)(255 * k)), LinearGradientModeHorizontal);
        GraphicsPath p;
        RoundRectPath(p, r, S(13));
        c.g.FillPath(&brush, &p);
    }
    SolidBrush knob(Mix(c.t.sub, Color(255, 255, 255, 255), k));
    const float d = S(16) + S(4) * k;
    c.g.FillEllipse(&knob, r.X + S(5) - S(2) * k + k * S(20), cy - d / 2, d, d);
    // The whole row toggles, not just the switch.
    AddHot(RectF(c.x - S(8), cy - S(rowH / 2) + 1, c.w + S(16), S(rowH) - 2), act, arg);
}

void Segmented(Ctx &c, float right, float cy, const std::vector<std::wstring> &opts, int selected, Act act)
{
    Font font(&c.f.semi, S(12.5f), FontStyleRegular, UnitPixel);
    std::vector<float> widths;
    float total = S(4);
    for (const auto &o : opts)
    {
        widths.push_back(std::max(S(44), TextWidth(c.g, o, font) + S(22)));
        total += widths.back();
    }
    RectF box(right - total, cy - S(16), total, S(32));
    FillRound(c.g, box, S(10), c.t.track);
    float x = box.X + S(2);
    for (size_t i = 0; i < opts.size(); ++i)
    {
        RectF seg(x, box.Y + S(2), widths[i], box.Height - S(4));
        bool sel = (int)i == selected;
        if (sel) FillAccent(c.g, c.t, seg, S(8));
        else if (IsHover(act, (int)i)) FillRound(c.g, seg, S(6), c.t.hover);
        Text(c.g, opts[i], font, sel ? Color(255, 255, 255, 255) : c.t.text, seg, StringAlignmentCenter,
             StringAlignmentCenter);
        AddHot(seg, act, (int)i);
        x += widths[i];
    }
}

void Stepper(Ctx &c, float right, float cy, const std::wstring &value, Act act, bool canDown, bool canUp,
             int argDown = -1, int argUp = +1)
{
    Font sign(&c.f.semi, S(16), FontStyleRegular, UnitPixel);
    Font val(&c.f.semi, S(13.5f), FontStyleRegular, UnitPixel);
    RectF plus(right - S(32), cy - S(16), S(32), S(32));
    const float vw = std::max(S(84), TextWidth(c.g, value, val) + S(14));
    RectF text(plus.X - vw, cy - S(16), vw, S(32));
    RectF minus(text.X - S(32), cy - S(16), S(32), S(32));
    auto button = [&](const RectF &r, const wchar_t *label, int arg, bool enabled) {
        FillRound(c.g, r, S(8), enabled && IsHover(act, arg) ? c.t.hover : c.t.track);
        Text(c.g, label, sign, enabled ? c.t.text : WithAlpha(c.t.sub, 120), r, StringAlignmentCenter,
             StringAlignmentCenter);
        if (enabled) AddHot(r, act, arg);
    };
    button(minus, L"−", argDown, canDown);
    Text(c.g, value, val, c.t.text, text, StringAlignmentCenter, StringAlignmentCenter);
    button(plus, L"+", argUp, canUp);
}

void Button(Ctx &c, float right, float cy, const std::wstring &label, Act act, int arg, bool enabled = true)
{
    Font font(&c.f.semi, S(12.5f), FontStyleRegular, UnitPixel);
    const float w = TextWidth(c.g, label, font) + S(28);
    RectF r(right - w, cy - S(16), w, S(32));
    FillRound(c.g, r, S(8), enabled && IsHover(act, arg) ? c.t.hover : c.t.track);
    Text(c.g, label, font, enabled ? c.t.text : WithAlpha(c.t.sub, 120), r, StringAlignmentCenter, StringAlignmentCenter);
    if (enabled) AddHot(r, act, arg);
}

// Title and description on the left of a row.
void RowText(Ctx &full, float y, const std::wstring &title, const std::wstring &desc, float controlW,
             const wchar_t *glyph = nullptr)
{
    Ctx c = full;
    if (glyph)
    {
        const RectF tile(c.x, y + S(kRowH / 2 - 18), S(36), S(36));
        FillRound(c.g, tile, S(11), WithAlpha(c.t.accent, 38));
        Font icon(&c.f.icons, S(15), FontStyleRegular, UnitPixel);
        Text(c.g, glyph, icon, c.t.accent, tile, StringAlignmentCenter, StringAlignmentCenter, false);
        c.x += S(50);
        c.w -= S(50);
    }
    Font tf(&c.f.ui, S(14), FontStyleRegular, UnitPixel);
    Font df(&c.f.ui, S(12), FontStyleRegular, UnitPixel);
    float w = c.w - controlW - S(12);
    if (desc.empty()) Text(c.g, title, tf, c.t.text, RectF(c.x, y, w, S(kRowH)), StringAlignmentNear, StringAlignmentCenter);
    else
    {
        Text(c.g, title, tf, c.t.text, RectF(c.x, y + S(13), w, S(19)));
        Text(c.g, desc, df, c.t.sub, RectF(c.x, y + S(33), w, S(17)));
    }
}

void Separator(Ctx &c, float y)
{
    Pen p(WithAlpha(c.t.border, 200), 1);
    c.g.DrawLine(&p, c.x, y, c.x + c.w, y);
}

void CardBack(Graphics &g, const Theme &t, const RectF &card)
{
    // Soft cards: a faint shadow below instead of a frame.
    FillRound(g, RectF(card.X + S(2), card.Y + S(4), card.Width - S(4), card.Height), S(kRadius), Color(38, 8, 4, 30));
    FillRound(g, card, S(kRadius), t.card);
    GraphicsPath p;
    RoundRectPath(p, card, S(kRadius));
    Pen border(WithAlpha(t.border, 150), 1);
    g.DrawPath(&border, &p);
}

// A titled card of a known height; `rows` draws into it. Returns where the next one starts.
template <class F>
float Section(Graphics &g, const Theme &t, const Fonts &f, float y, const std::wstring &title, float h, F rows)
{
    const float x = S(kSide + kPad), w = S(kWidth - kSide - 2 * kPad);
    if (!title.empty())
    {
        Font sf(&f.semi, S(12.5f), FontStyleRegular, UnitPixel);
        Text(g, title, sf, t.sub, RectF(x + S(4), y, w, S(18)));
        y += S(26);
    }
    RectF card(x, y, w, h);
    CardBack(g, t, card);
    Ctx c{g, t, f, card.X + S(16), card.Width - S(32)};
    rows(c, card.Y);
    return y + h + S(20);
}

// What the taskbar will look like: sample devices covering every color (normal, charging, getting low, low)
// drawn by the same code as the taskbar widget, on a strip in the taskbar's color.
void DrawPreview(Graphics &g, const Theme &t, const Fonts &f, const Values &v, const RectF &box)
{
    widget::Look look;
    look.style = (widget::Style)v.widgetStyle;
    look.badge = v.connBadge;
    look.light = widget::LightTaskbar();
    look.scale = g_scale;
    const std::vector<widget::Item> sample = {
        {"mouse", 93, false, false, widget::Conn::Receiver},
        {"headset", 60, true, false, widget::Conn::Bluetooth},
        {"headset", 33, false, false, widget::Conn::Bluetooth},
        {"keyboard", 12, false, false, widget::Conn::Bluetooth},
    };
    widget::Layout layout = widget::Measure(sample, look);

    Font cap(&f.semi, S(11.5f), FontStyleRegular, UnitPixel);
    Text(g, tx(L"Önizleme", L"Preview"), cap, t.sub, RectF(box.X, box.Y - S(2), box.Width, S(15)));
    RectF strip(box.X, box.Y + S(18), box.Width, box.Height - S(18));
    FillRound(g, strip, S(8), look.light ? Color(255, 238, 238, 238) : Color(255, 32, 32, 32));
    // The widget sits next to the clock: right-aligned, with a hint of the clock after it.
    Font clock(&f.ui, S(11.5f), FontStyleRegular, UnitPixel);
    Color clockColor = look.light ? Color(255, 20, 20, 20) : Color(255, 255, 255, 255);
    float clockW = S(46);
    Text(g, L"12:34", clock, clockColor, RectF(strip.X + strip.Width - clockW, strip.Y, clockW - S(8), strip.Height),
         StringAlignmentFar, StringAlignmentCenter);
    float wx = strip.X + strip.Width - clockW - S(6) - layout.width;
    GraphicsState state = g.Save();
    g.TranslateTransform(std::max(strip.X + S(4), wx), strip.Y);
    widget::Draw(g, sample, look, layout, strip.Height, -1);
    g.Restore(state);
}

// ---- pages ----

float PageGeneral(Graphics &g, const Theme &t, const Fonts &f, const Values &v, float y)
{
    y = Section(g, t, f, y, tx(L"Başlangıç", L"Startup"), S(3 * kRowH), [&](Ctx &c, float ry) {
        // Named in both languages, so it can be found whichever language is on.
        RowText(c, ry, L"Dil · Language", tx(L"Otomatik = Windows dili", L"Auto follows Windows"), S(250), L"\uE774");
        Segmented(c, c.x + c.w, ry + S(kRowH / 2), {tx(L"Otomatik", L"Auto"), L"Türkçe", L"English"}, v.language,
                  kActLanguage);
        Separator(c, ry += S(kRowH));
        RowText(c, ry, tx(L"Windows ile başlat", L"Start with Windows"),
                tx(L"Oturum açınca tepside hazır olur", L"Ready in the tray when you sign in"), S(60), L"\uE7E8");
        Toggle(c, c.x + c.w, ry + S(kRowH / 2), v.autostart, kActAutostart);
        Separator(c, ry += S(kRowH));
        RowText(c, ry, tx(L"Güncellemeleri denetle", L"Check for updates"),
                tx(L"Günde bir kez GitHub'a sorar; kişisel bilgi gönderilmez",
                   L"Asks GitHub once a day; nothing personal is sent"), S(60), L"\uE895");
        Toggle(c, c.x + c.w, ry + S(kRowH / 2), v.autoUpdate, kActAutoUpdate);
    });
    return Section(g, t, f, y, tx(L"Okuma", L"Reading"), S(kRowH), [&](Ctx &c, float ry) {
        // Only the engine follows this interval; Bluetooth headsets are read every minute and on connect.
        RowText(c, ry, tx(L"Okuma aralığı", L"Read interval"), tx(L"Dongle'lı cihazlar için", L"For dongle devices"),
                S(230), L"\uE823");
        int sel = 1;
        for (int i = 0; i < 4; ++i)
            if (kPollChoices[i] == v.pollMinutes) sel = i;
        Segmented(c, c.x + c.w, ry + S(kRowH / 2),
                  {FormatHours(2 / 60.0), FormatHours(5 / 60.0), FormatHours(10 / 60.0), FormatHours(15 / 60.0)}, sel,
                  kActPoll);
    });
}

float PageAppearance(Graphics &g, const Theme &t, const Fonts &f, const Values &v, float y)
{
    constexpr float previewH = 88;
    y = Section(g, t, f, y, tx(L"Görev çubuğu", L"Taskbar"), S(previewH + 5 * kRowH), [&](Ctx &c, float ry) {
        DrawPreview(g, t, f, v, RectF(c.x, ry + S(14), c.w, S(previewH - 22)));
        Separator(c, ry += S(previewH));
        RowText(c, ry, tx(L"Görev çubuğunda göster", L"Show on the taskbar"),
                tx(L"Saatin solunda cihazlar ve yüzdeleri", L"Devices and their levels next to the clock"), S(60), L"\uE737");
        Toggle(c, c.x + c.w, ry + S(kRowH / 2), v.taskbar, kActTaskbar);
        Separator(c, ry += S(kRowH));
        RowText(c, ry, tx(L"Tüm monitörlerde", L"On all monitors"),
                tx(L"Her ekranın görev çubuğunda", L"On every screen's taskbar"), S(60), L"\uE7F4");
        Toggle(c, c.x + c.w, ry + S(kRowH / 2), v.allMonitors, kActAllMonitors);
        Separator(c, ry += S(kRowH));
        RowText(c, ry, tx(L"Stil", L"Style"), L"", S(320), L"\uE771");
        Segmented(c, c.x + c.w, ry + S(kRowH / 2),
                  {tx(L"Klasik", L"Classic"), tx(L"Kompakt", L"Compact"), tx(L"Halka", L"Ring"), tx(L"Pil", L"Battery")},
                  v.widgetStyle, kActStyle);
        Separator(c, ry += S(kRowH));
        RowText(c, ry, tx(L"Bağlantı rozeti", L"Connection badge"),
                tx(L"İkonun köşesinde Bluetooth / alıcı işareti", L"Bluetooth / receiver mark on the icon"), S(60), L"\uE702");
        Toggle(c, c.x + c.w, ry + S(kRowH / 2), v.connBadge, kActBadge);
        Separator(c, ry += S(kRowH));
        RowText(c, ry, tx(L"Tepsi simgesi", L"Tray icon"),
                tx(L"En düşük pilli cihazı gösterir", L"Shows the device with the lowest battery"), S(170), L"\uEBAA");
        Segmented(c, c.x + c.w, ry + S(kRowH / 2), {tx(L"Halka", L"Ring"), tx(L"Yüzde", L"Number")}, v.trayStyle,
                  kActTray);
    });
    return Section(g, t, f, y, tx(L"Uygulama", L"App"), S(2 * kRowH), [&](Ctx &c, float ry) {
        RowText(c, ry, tx(L"Tema", L"Theme"), tx(L"Panel, menü ve bu pencere", L"Panel, menu and this window"), S(230), L"\uE706");
        Segmented(c, c.x + c.w, ry + S(kRowH / 2),
                  {tx(L"Otomatik", L"Auto"), tx(L"Açık", L"Light"), tx(L"Koyu", L"Dark")}, v.theme, kActTheme);
        Separator(c, ry += S(kRowH));
        RowText(c, ry, tx(L"Yüzde biçimi", L"Percent style"), L"", S(130), L"\uE8EF");
        Segmented(c, c.x + c.w, ry + S(kRowH / 2), {L"%50", L"50%"}, v.percentFirst ? 0 : 1, kActPercent);
    });
}

float PageDevices(Graphics &g, const Theme &t, const Fonts &f, const Values &v, float y)
{
    constexpr float headH = 60, optH = 46;
    const float x = S(kSide + kPad), w = S(kWidth - kSide - 2 * kPad);
    Font nf(&f.semi, S(13.5f), FontStyleRegular, UnitPixel);
    Font df(&f.ui, S(12), FontStyleRegular, UnitPixel);
    Font glyph(&f.icons, S(15), FontStyleRegular, UnitPixel);
    Font chevron(&f.icons, S(11), FontStyleRegular, UnitPixel);
    if (g_devices.empty())
    {
        Text(g, tx(L"Henüz cihaz yok. Bir cihaz okununca burada görünür.",
                   L"No devices yet. One shows up here once it has been read."),
             df, t.sub, RectF(x + S(4), y, w, S(20)));
        return y + S(32);
    }
    for (size_t i = 0; i < g_devices.size(); ++i)
    {
        const Device &d = g_devices[i];
        const bool open = d.key == g_expanded;
        const int arg = (int)i;
        const float h = S(headH) + (open ? S(5 * optH) : 0);
        CardBack(g, t, RectF(x, y, w, h));
        if (IsHover(kActExpand, arg)) FillRound(g, RectF(x + 2, y + 2, w - 4, S(headH) - 4), S(8), WithAlpha(t.hover, 110));
        Ctx c{g, t, f, x + S(16), w - S(32)};

        RectF ic(c.x, y + S(14), S(32), S(32));
        SolidBrush icBg(WithAlpha(d.connected ? t.accent : t.sub, 40));
        g.FillEllipse(&icBg, ic);
        Text(g, KindGlyph(d.kind), glyph, d.connected ? t.accent : t.sub, ic, StringAlignmentCenter, StringAlignmentCenter);
        const std::wstring own = DeviceName(d.key);
        Text(g, own.empty() ? Widen(d.name) : own, nf, t.text, RectF(c.x + S(44), y + S(12), c.w - S(80), S(19)));
        std::wstring state = ViaText(d.via) + L" · " +
                             (d.connected ? tx(L"bağlı", L"connected")
                                          : tx(L"son görülme ", L"last seen ") + FormatAgo(g_now - d.lastSeen));
        if (HiddenOnTaskbar(d.key)) state += tx(L" · gizli", L" · hidden");
        if (Pinned(d.key)) state += tx(L" · sabit", L" · pinned");
        if (Muted(d.key)) state += tx(L" · sessiz", L" · muted");
        Text(g, state, df, t.sub, RectF(c.x + S(44), y + S(32), c.w - S(80), S(16)));
        Text(g, open ? L"\uE70E" : L"\uE70D", chevron, t.sub, RectF(c.x + c.w - S(24), y, S(24), S(headH)),
             StringAlignmentCenter, StringAlignmentCenter, false);
        AddHot(RectF(x + 2, y + 2, w - 4, S(headH) - 4), kActExpand, arg);

        if (open)
        {
            float ry = y + S(headH);
            auto label = [&](const std::wstring &s) {
                Separator(c, ry);
                Text(g, s, df, t.text, RectF(c.x + S(44), ry, c.w - S(220), S(optH)), StringAlignmentNear,
                     StringAlignmentCenter);
            };
            label(tx(L"Görünen ad (boş = cihazın adı)", L"Shown name (empty = the device's)"));
            // The box around the edit control, which is placed over it after painting.
            RectF box(c.x + c.w - S(190), ry + S(7), S(190), S(32));
            FillRound(g, box, S(8), t.track);
            g_editRect = {(LONG)(box.X + S(10)), (LONG)(box.Y + S(7)), (LONG)(box.X + box.Width - S(8)),
                          (LONG)(box.Y + S(26))};
            g_editKey = d.key;
            AddHot(box, kActName, arg);
            ry += S(optH);
            label(tx(L"Görev çubuğunda göster", L"Show on the taskbar"));
            Toggle(c, c.x + c.w, ry + S(optH / 2), !HiddenOnTaskbar(d.key), kActShow, arg, optH);
            ry += S(optH);
            label(tx(L"Bağlı değilken de göster", L"Keep when disconnected"));
            Toggle(c, c.x + c.w, ry + S(optH / 2), Pinned(d.key), kActPin, arg, optH);
            ry += S(optH);
            label(tx(L"Bu cihaz için bildirimler", L"Notifications for this device"));
            Toggle(c, c.x + c.w, ry + S(optH / 2), !Muted(d.key), kActMute, arg, optH);
            ry += S(optH);
            label(tx(L"Düşük pil eşiği", L"Low battery level"));
            const int low = DeviceLowPercent(d.key);
            Stepper(c, c.x + c.w, ry + S(optH / 2),
                    low ? FormatPercent(low) : tx(L"Genel (", L"Default (") + FormatPercent(v.lowPercent) + L")",
                    kActDevLow, low > 0, low < 50, arg * 2, arg * 2 + 1);
        }
        y += h + S(10);
    }
    return y + S(10);
}

float PageAlerts(Graphics &g, const Theme &t, const Fonts &f, const Values &v, float y)
{
    y = Section(g, t, f, y, L"", S(3 * kRowH), [&](Ctx &c, float ry) {
        RowText(c, ry, tx(L"Bildirimler", L"Notifications"), tx(L"Tümünü açar ya da kapatır", L"Turns all of them on or off"),
                S(60), L"\uEA8F");
        Toggle(c, c.x + c.w, ry + S(kRowH / 2), v.notify, kActNotify);
        Separator(c, ry += S(kRowH));
        RowText(c, ry, tx(L"Bildirim sesi", L"Notification sound"), L"", S(60), L"\uE767");
        Toggle(c, c.x + c.w, ry + S(kRowH / 2), v.sound, kActSound);
        Separator(c, ry += S(kRowH));
        RowText(c, ry, tx(L"Deneme bildirimi", L"Test notification"),
                tx(L"Görünmüyorsa Windows'un Odak Yardımı'na bakın", L"Not showing? Check Windows' Focus assist"), S(120), L"\uE724");
        Button(c, c.x + c.w, ry + S(kRowH / 2), tx(L"Gönder", L"Send"), kActRequest, kTestNotification, v.notify);
    });
    y = Section(g, t, f, y, tx(L"Düşük pil", L"Low battery"), S(4 * kRowH), [&](Ctx &c, float ry) {
        RowText(c, ry, tx(L"Düşük pil uyarısı", L"Low battery alert"), L"", S(60), L"\uE851");
        Toggle(c, c.x + c.w, ry + S(kRowH / 2), v.alertLow, kActAlertLow);
        Separator(c, ry += S(kRowH));
        RowText(c, ry, tx(L"Uyarı seviyesi", L"Alert level"),
                tx(L"Cihaza özel eşik: Cihazlar sayfası", L"Per device: see the Devices page"), S(160), L"\uE7BA");
        Stepper(c, c.x + c.w, ry + S(kRowH / 2), FormatPercent(v.lowPercent), kActLowPercent, v.lowPercent > 5,
                v.lowPercent < 50);
        Separator(c, ry += S(kRowH));
        RowText(c, ry, tx(L"Kalan süre uyarısı", L"Remaining time alert"),
                tx(L"Tahmini kullanım bu kadar kalınca", L"When this much use is predicted to be left"), S(160), L"\uE916");
        Stepper(c, c.x + c.w, ry + S(kRowH / 2), FormatHours(v.lowMinutes / 60.0), kActLowMinutes,
                v.lowMinutes > kMinuteSteps[0], v.lowMinutes < kMinuteSteps[6]);
        Separator(c, ry += S(kRowH));
        RowText(c, ry, tx(L"Uyarıyı tekrarla", L"Repeat the alert"),
                tx(L"Şarja takılana kadar", L"Until it is plugged in"), S(260), L"\uE8EE");
        int sel = 0;
        for (int i = 0; i < 4; ++i)
            if (kRepeatChoices[i] == v.repeatMinutes) sel = i;
        Segmented(c, c.x + c.w, ry + S(kRowH / 2),
                  {tx(L"Bir kez", L"Once"), FormatHours(15 / 60.0), FormatHours(30 / 60.0), FormatHours(1)}, sel, kActRepeat);
    });
    return Section(g, t, f, y, tx(L"Şarj", L"Charging"), S(2 * kRowH), [&](Ctx &c, float ry) {
        RowText(c, ry, tx(L"Doldu bildirimi", L"Fully charged"), L"", S(60), L"\uE83E");
        Toggle(c, c.x + c.w, ry + S(kRowH / 2), v.alertFull, kActAlertFull);
        Separator(c, ry += S(kRowH));
        RowText(c, ry, tx(L"Pil koruma", L"Battery care"),
                tx(L"Şarjda %80'e gelince hatırlat", L"Remind me at 80% while charging"), S(60), L"\uEB51");
        Toggle(c, c.x + c.w, ry + S(kRowH / 2), v.limit80, kActLimit80);
    });
}

float PageAbout(Graphics &g, const Theme &t, const Fonts &f, float y)
{
    y = Section(g, t, f, y, L"", S(2 * kRowH), [&](Ctx &c, float ry) {
        RowText(c, ry, std::wstring(L"Phevy Battery ") + Widen(APP_VERSION_STR),
                tx(L"Açık kaynak, MIT lisansı", L"Open source, MIT license"), S(160), L"\uE946");
        Button(c, c.x + c.w, ry + S(kRowH / 2), tx(L"Şimdi denetle", L"Check now"), kActRequest, kCheckUpdates);
        Separator(c, ry += S(kRowH));
        RowText(c, ry, L"GitHub", L"github.com/phevyy/phevy_battery", S(100), L"\uE71B");
        Button(c, c.x + c.w, ry + S(kRowH / 2), tx(L"Aç", L"Open"), kActRepo, 0);
    });
    y = Section(g, t, f, y, tx(L"Yardım", L"Help"), S(3 * kRowH), [&](Ctx &c, float ry) {
        RowText(c, ry, tx(L"Cihazım görünmüyor", L"My device is missing"),
                tx(L"Bir rapor hazırlar; hiçbir yere gönderilmez", L"Writes a report; nothing is sent"), S(130), L"\uE9CE");
        Button(c, c.x + c.w, ry + S(kRowH / 2), tx(L"Rapor yaz", L"Write report"), kActRequest, kReportDevice);
        Separator(c, ry += S(kRowH));
        RowText(c, ry, tx(L"Veri klasörü", L"Data folder"), tx(L"Pil geçmişi burada tutulur", L"Where the history is kept"),
                S(100), L"\uE838");
        Button(c, c.x + c.w, ry + S(kRowH / 2), tx(L"Aç", L"Open"), kActRequest, kOpenData);
        Separator(c, ry += S(kRowH));
        RowText(c, ry, tx(L"Lisanslar", L"Licenses"), L"BatteryHub (GPL-3.0)", S(100), L"\uE8A5");
        Button(c, c.x + c.w, ry + S(kRowH / 2), tx(L"Aç", L"Open"), kActRequest, kOpenLicenses);
    });
    return Section(g, t, f, y, L"", S(kRowH), [&](Ctx &c, float ry) {
        RowText(c, ry, tx(L"Ayarları sıfırla", L"Reset settings"),
                tx(L"Pil geçmişi silinmez", L"The battery history is kept"), S(110), L"\uE72C");
        Button(c, c.x + c.w, ry + S(kRowH / 2), tx(L"Sıfırla", L"Reset"), kActReset, 0);
    });
}

const wchar_t *Lang_(const wchar_t *tr, const wchar_t *en) { return Language() == Lang::Tr ? tr : en; }

const wchar_t *PageTitle(int page)
{
    switch (page)
    {
    case kGeneral: return Lang_(L"Genel", L"General");
    case kAppearance: return Lang_(L"Görünüm", L"Appearance");
    case kDevices: return Lang_(L"Cihazlar", L"Devices");
    case kAlerts: return Lang_(L"Bildirimler", L"Notifications");
    default: return Lang_(L"Hakkında", L"About");
    }
}

void Setup(Graphics &g)
{
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
    g.SetPixelOffsetMode(PixelOffsetModeHalf);
}

void DrawHeader(int W)
{
    {
        Graphics g(g_header.dc);
        Setup(g);
        Fonts f;
        // Header: the name, and each connected device's level as a ring.
        const RectF band(0, 0, (REAL)W, S(kHeaderH));
        LinearGradientBrush brush(RectF(-1, -1, (REAL)W + 2, band.Height + 2), Color(255, 62, 36, 150),
                                  Color(255, 160, 62, 190), 18.0f);
        g.FillRectangle(&brush, band);
        g.SetClip(band); // the soft circles stay inside the header
        SolidBrush glow(Color(22, 255, 255, 255));
        g.FillEllipse(&glow, S(-60), S(-110), S(260), S(220));
        g.FillEllipse(&glow, (REAL)W - S(190), S(34), S(250), S(220));
        g.ResetClip();
        const Color white(255, 255, 255, 255), soft(255, 224, 214, 255);
        Font brand(&f.semi, S(22), FontStyleRegular, UnitPixel);
        Font sub(&f.ui, S(12.5f), FontStyleRegular, UnitPixel);
        Font pct(&f.semi, S(12), FontStyleRegular, UnitPixel);
        Font glyph(&f.icons, S(17), FontStyleRegular, UnitPixel);
        Text(g, L"Phevy Battery", brand, white, RectF(S(84), S(38), S(240), S(30)));
        Text(g, tx(L"Ayarlar · değişiklikler anında uygulanır", L"Settings · changes apply right away"), sub, soft,
             RectF(S(84), S(70), S(260), S(18)));
        std::vector<const Device *> on;
        for (const Device &d : g_devices)
            if (d.connected && d.percent >= 0 && on.size() < 4) on.push_back(&d);
        for (size_t i = 0; i < on.size(); ++i)
        {
            const Device &d = *on[i];
            const float x = (REAL)W - S(kPad) - S(70) * (on.size() - i) + S(11);
            const RectF ring(x, S(24), S(50), S(50));
            Pen back(Color(60, 255, 255, 255), S(4.5f)), arc(d.charging ? Color(255, 120, 200, 255)
                                                              : d.percent <= 20 ? Color(255, 255, 122, 136)
                                                              : d.percent <= 40 ? Color(255, 255, 206, 92)
                                                                                : Color(255, 92, 240, 168), S(4.5f));
            arc.SetStartCap(LineCapRound);
            arc.SetEndCap(LineCapRound);
            g.DrawEllipse(&back, ring);
            g.DrawArc(&arc, ring, -90.0f, 3.6f * Glide(3000 + (int)i, (float)d.percent, 0.0f));
            Text(g, KindGlyph(d.kind), glyph, white, ring, StringAlignmentCenter, StringAlignmentCenter, false);
            Text(g, FormatPercent(d.percent), pct, white, RectF(x - S(8), S(82), S(66), S(18)), StringAlignmentCenter);
        }
    }
    if (HICON mark = (HICON)LoadImageW(g_inst, MAKEINTRESOURCEW(1), IMAGE_ICON, (int)S(46), (int)S(46), LR_DEFAULTCOLOR))
    {
        DrawIconEx(g_header.dc, (int)S(26), (int)S(38), mark, (int)S(46), (int)S(46), 0, nullptr, DI_NORMAL);
        DestroyIcon(mark);
    }
}

// Draws the chosen page into its layer, whose top is the line under the tabs.
void DrawPage(HDC like, int W, int H)
{
    const Theme t = CurrentTheme();
    const Values v = Load();
    const int top = (int)S(kTop);
    g_pageLayer.Ensure(like, W, std::max((int)std::ceil(g_contentH) - top, H - top));
    for (int pass = 0; pass < 2; ++pass) // again if the page turned out taller than the layer
    {
        g_pageHot.clear();
        g_hot.clear();
        SetRectEmpty(&g_editRect);
        g_moving = false;
        {
            Graphics g(g_pageLayer.dc);
            Setup(g);
            Fonts f;
            SolidBrush bg(t.bg);
            g.FillRectangle(&bg, 0, 0, W, g_pageLayer.h);
            g.TranslateTransform(0, (REAL)-top);
            float y = S(kTop + 6);
            switch (g_page)
            {
            case kGeneral: y = PageGeneral(g, t, f, v, y); break;
            case kAppearance: y = PageAppearance(g, t, f, v, y); break;
            case kDevices: y = PageDevices(g, t, f, v, y); break;
            case kAlerts: y = PageAlerts(g, t, f, v, y); break;
            default: y = PageAbout(g, t, f, y); break;
            }
            g_contentH = y;
        }
        g_pageHot.swap(g_hot);
        g_pageEdit = g_editRect;
        g_pageMoving = g_moving;
        if (!g_pageLayer.Ensure(like, W, std::max((int)std::ceil(g_contentH) - top, H - top))) break;
    }
}

void Paint(HWND hwnd, HDC hdc)
{
    RECT rc;
    GetClientRect(hwnd, &rc);
    const int W = rc.right, H = rc.bottom, top = (int)S(kTop);

    const Theme t = CurrentTheme();
    g_frame.Ensure(hdc, W, H);
    const bool resized = g_header.Ensure(hdc, W, (int)S(kHeaderH));
    bool moving = false;

    if (g_dirty || resized || g_headerMoving)
    {
        g_moving = false;
        DrawHeader(W);
        g_headerMoving = g_moving;
    }
    if (g_dirty || g_pageDirty || resized || g_pageMoving)
    {
        // The window title follows the language too.
        std::wstring caption = tx(L"Phevy Battery — Ayarlar", L"Phevy Battery — Settings");
        wchar_t current[128];
        GetWindowTextW(hwnd, current, 128);
        if (caption != current) SetWindowTextW(hwnd, caption.c_str());
        DrawPage(hdc, W, H);
    }
    g_dirty = g_pageDirty = false;
    g_moving = false;

    // How far this frame moves depends on the time since the last one, so the speed is the same on any screen.
    // Timed after the layers are drawn, so that a long first draw does not make the motion jump.
    static LARGE_INTEGER last{}, freq{};
    static bool wasMoving = false;
    LARGE_INTEGER now;
    if (!freq.QuadPart) QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&now);
    const float dt = wasMoving ? std::min(0.05f, (float)(now.QuadPart - last.QuadPart) / freq.QuadPart) : 1.0f / 60;
    last = now;
    g_step = 1.0f - std::exp(-dt / 0.055f);

    const float maxScroll = std::max(0.0f, g_contentH - H);
    g_scrollTarget = std::clamp(g_scrollTarget, 0.0f, maxScroll);
    g_scroll = std::clamp(g_scroll, 0.0f, maxScroll);
    if (std::fabs(g_scrollTarget - g_scroll) > 0.5f)
    {
        g_scroll += (g_scrollTarget - g_scroll) * (g_motion ? g_step : 1.0f);
        moving = true;
    }
    else g_scroll = g_scrollTarget;
    const int scroll = (int)std::lround(g_scroll);

    // The page: copied from its layer, sliding up and fading in when just chosen.
    const float in = Glide(2, 1.0f, 0.0f);
    const int rise = (int)std::lround((1.0f - in) * S(18));
    {
        const HBRUSH back = CreateSolidBrush(RGB(t.bg.GetR(), t.bg.GetG(), t.bg.GetB()));
        const RECT under{0, (int)S(kHeaderH), W, H};
        FillRect(g_frame.dc, &under, back);
        DeleteObject(back);
    }
    const int view = std::min(H - top - rise, g_pageLayer.h - scroll);
    if (in >= 1.0f) BitBlt(g_frame.dc, 0, top, W, view, g_pageLayer.dc, 0, scroll, SRCCOPY);
    else if (view > 0)
    {
        const BLENDFUNCTION fade{AC_SRC_OVER, 0, (BYTE)std::clamp((int)(255 * in), 0, 255), 0};
        AlphaBlend(g_frame.dc, 0, top + rise, W, view, g_pageLayer.dc, 0, scroll, W, view, fade);
    }
    BitBlt(g_frame.dc, 0, 0, W, (int)S(kHeaderH), g_header.dc, 0, 0, SRCCOPY);

    g_hot.clear();
    {
        Graphics g(g_frame.dc);
        Setup(g);
        Fonts f;
        // Tabs: a pill that glides to the chosen page.
        {
            static const wchar_t *const kIcons[] = {L"\uE713", L"\uE790", L"\uE772", L"\uEA8F", L"\uE946"};
            const RectF bar(S(kPad), S(kHeaderH + 10), (REAL)W - S(2 * kPad), S(44));
            FillRound(g, bar, S(22), t.card);
            const float tw = (bar.Width - S(8)) / kPages;
            const float at = Glide(1, (float)g_page);
            FillAccent(g, t, RectF(bar.X + S(4) + tw * at, bar.Y + S(4), tw, bar.Height - S(8)), S(18));
            Font label(&f.semi, S(12.5f), FontStyleRegular, UnitPixel);
            Font icon(&f.icons, S(13), FontStyleRegular, UnitPixel);
            for (int i = 0; i < kPages; ++i)
            {
                const RectF r(bar.X + S(4) + tw * i, bar.Y + S(4), tw, bar.Height - S(8));
                const float hover = Glide(2000 + i, IsHover(kActPage, i) && i != g_page ? 1.0f : 0.0f);
                if (hover > 0.01f) FillRound(g, r, S(18), WithAlpha(t.hover, (BYTE)(255 * hover)));
                const Color ink = Mix(t.sub, Color(255, 255, 255, 255), 1.0f - std::min(1.0f, std::fabs(at - i)));
                const float textW = TextWidth(g, PageTitle(i), label), x = r.X + (r.Width - textW - S(22)) / 2;
                Text(g, kIcons[i], icon, ink, RectF(x, r.Y, S(16), r.Height), StringAlignmentCenter, StringAlignmentCenter, false);
                Text(g, PageTitle(i), label, ink, RectF(x + S(22), r.Y, textW + S(4), r.Height), StringAlignmentNear,
                     StringAlignmentCenter, false);
                AddHot(r, kActPage, i);
            }
        }

        // What can be clicked on the page, where it shows now.
        for (const Hot &h : g_pageHot)
        {
            RectF r(h.r.X, h.r.Y - scroll, h.r.Width, h.r.Height);
            if (r.Y < top) // scrolled under the tabs: only what still shows
            {
                const float hidden = top - r.Y;
                if (hidden >= r.Height) continue;
                r.Y += hidden;
                r.Height -= hidden;
            }
            g_hot.push_back({r, h.act, h.arg});
        }

        if (g_contentH > H) // where we are in a long page
        {
            const float track = H - S(kTop), len = std::max(S(30), track * track / (g_contentH - S(kTop)));
            const float top = S(kTop) + std::clamp(g_scroll / (g_contentH - H), 0.0f, 1.0f) * (track - len);
            FillRound(g, RectF(W - S(8), top + S(2), S(4), len - S(4)), S(2), WithAlpha(t.accent, 160));
        }
        // Keyboard focus ring
        for (const Hot &h : g_hot)
            if (h.act == g_focusAct && h.arg == g_focusArg)
            {
                GraphicsPath p;
                RectF r = h.r;
                r.Inflate(S(2), S(2));
                RoundRectPath(p, r, S(8));
                Pen ring(t.accent2, S(2));
                g.DrawPath(&ring, &p);
                break;
            }
    }
    BitBlt(hdc, 0, 0, W, H, g_frame.dc, 0, 0, SRCCOPY);

    // The name box follows the scroll; it waits while its page is still coming in.
    SetRectEmpty(&g_editRect);
    if (!IsRectEmpty(&g_pageEdit) && in >= 1.0f && g_page == kDevices)
    {
        g_editRect = g_pageEdit;
        OffsetRect(&g_editRect, 0, -scroll);
    }
    wasMoving = moving || g_moving || g_headerMoving || g_pageMoving;
    g_moving = wasMoving;
}

// ---- the device name box ----

void CommitName()
{
    if (!g_edit || g_editKey.empty()) return;
    wchar_t buf[64] = L"";
    GetWindowTextW(g_edit, buf, 64);
    std::wstring name = buf;
    while (!name.empty() && name.back() == L' ') name.pop_back();
    while (!name.empty() && name.front() == L' ') name.erase(0, 1);
    if (name == DeviceName(g_editKey)) return;
    SetDeviceName(g_editKey, name);
    PostMessageW(g_owner, g_changedMsg, kChanged, 0);
    Redraw();
}

void CloseEdit()
{
    if (!g_edit) return;
    CommitName();
    HWND e = g_edit;
    g_edit = nullptr;
    DestroyWindow(e);
}

LRESULT CALLBACK EditProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR)
{
    if (msg == WM_KEYDOWN && (wp == VK_RETURN || wp == VK_TAB || wp == VK_ESCAPE))
    {
        if (wp == VK_ESCAPE) SetWindowTextW(hwnd, DeviceName(g_editKey).c_str());
        SetFocus(g_wnd); // commits (EN_KILLFOCUS)
        if (wp == VK_TAB) PostMessageW(g_wnd, WM_KEYDOWN, VK_TAB, 0);
        return 0;
    }
    if (msg == WM_CHAR && (wp == VK_RETURN || wp == VK_TAB || wp == VK_ESCAPE)) return 0; // no beep
    return DefSubclassProc(hwnd, msg, wp, lp);
}

// Creates, moves or removes the edit control to match what was painted.
void PlaceEdit()
{
    const bool wanted = g_page == kDevices && !IsRectEmpty(&g_editRect);
    if (!wanted)
    {
        CloseEdit();
        return;
    }
    static std::string shown;
    if (!g_edit)
    {
        g_edit = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL, 0, 0, 10, 10, g_wnd, nullptr, g_inst, nullptr);
        if (!g_edit) return;
        SetWindowSubclass(g_edit, EditProc, 1, 0);
        SendMessageW(g_edit, EM_SETLIMITTEXT, 40, 0);
        shown.clear();
    }
    if (shown != g_editKey)
    {
        shown = g_editKey;
        if (g_editFont) DeleteObject(g_editFont);
        g_editFont = CreateFontW(-(int)S(13), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0,
                                 L"Segoe UI");
        SendMessageW(g_edit, WM_SETFONT, (WPARAM)g_editFont, TRUE);
        SetWindowTextW(g_edit, DeviceName(g_editKey).c_str());
    }
    RECT client;
    GetClientRect(g_wnd, &client);
    const bool visible = g_editRect.top >= (int)S(kTop) && g_editRect.bottom <= client.bottom;
    SetWindowPos(g_edit, nullptr, g_editRect.left, g_editRect.top, g_editRect.right - g_editRect.left,
                 g_editRect.bottom - g_editRect.top, SWP_NOZORDER | SWP_NOACTIVATE | (visible ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));
}

// ---- input ----

void SetPage(int page)
{
    CloseEdit();
    g_page = (page + kPages) % kPages;
    g_scroll = g_scrollTarget = 0;
    g_hover = -1;
    g_anim.erase(2); // the new page enters
    Redraw();
}

void ResetAll()
{
    const std::wstring text = tx(L"Ayarlar ve cihazlara verdiğin adlar, eşikler ve gizlemeler sıfırlansın mı?\n\n"
                                 L"Pil geçmişi, dil ve \"Windows ile başlat\" tercihi korunur.",
                                 L"Reset the settings and your device names, levels and hidden devices?\n\n"
                                 L"The battery history, the language and \"Start with Windows\" are kept.");
    if (MessageBoxW(g_wnd, text.c_str(), L"Phevy Battery", MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES) return;
    const Values old = Load();
    for (const wchar_t *sub : {kHiddenKey, kNamesKey, kMutedKey, kLowKey, kPinKey}) RegDeleteKeyW(HKEY_CURRENT_USER, sub);
    Values v;
    v.language = old.language;
    v.autostart = old.autostart;
    v.percentFirst = old.language == 1 || (old.language == 0 && SystemLanguage() == Lang::Tr);
    Save(v);
}

void Activate(const Hot &h)
{
    CommitName();
    if (h.act == kActPage)
    {
        SetPage(h.arg);
        return;
    }
    const int dev = h.act == kActDevLow ? h.arg / 2 : h.arg;
    const bool devOk = dev >= 0 && dev < (int)g_devices.size();
    Values v = Load();
    switch (h.act)
    {
    case kActLanguage:
        v.language = std::clamp(h.arg, 0, 2);
        // Each language's usual percent style; the user can still pick the other one.
        v.percentFirst = v.language == 1 || (v.language == 0 && SystemLanguage() == Lang::Tr);
        break;
    case kActAutostart: v.autostart = !v.autostart; break;
    case kActNotify: v.notify = !v.notify; break;
    case kActTaskbar: v.taskbar = !v.taskbar; break;
    case kActAllMonitors: v.allMonitors = !v.allMonitors; break;
    case kActPercent: v.percentFirst = h.arg == 0; break;
    case kActStyle: v.widgetStyle = std::clamp(h.arg, 0, 3); break;
    case kActBadge: v.connBadge = !v.connBadge; break;
    case kActAutoUpdate: v.autoUpdate = !v.autoUpdate; break;
    case kActLowPercent: v.lowPercent = std::clamp(v.lowPercent + 5 * h.arg, 5, 50); break;
    case kActLowMinutes:
    {
        int i = 0;
        while (i < 6 && kMinuteSteps[i] < v.lowMinutes) ++i;
        i = std::clamp(i + h.arg, 0, 6);
        v.lowMinutes = kMinuteSteps[i];
        break;
    }
    case kActLimit80: v.limit80 = !v.limit80; break;
    case kActPoll: v.pollMinutes = kPollChoices[std::clamp(h.arg, 0, 3)]; break;
    case kActTheme: v.theme = std::clamp(h.arg, 0, 2); break;
    case kActTray: v.trayStyle = std::clamp(h.arg, 0, 1); break;
    case kActAlertLow: v.alertLow = !v.alertLow; break;
    case kActAlertFull: v.alertFull = !v.alertFull; break;
    case kActRepeat: v.repeatMinutes = kRepeatChoices[std::clamp(h.arg, 0, 3)]; break;
    case kActSound: v.sound = !v.sound; break;
    case kActReset:
        CloseEdit();
        ResetAll();
        v = Load();
        break;
    case kActRequest:
        PostMessageW(g_owner, g_changedMsg, (WPARAM)h.arg, 0);
        return;
    case kActRepo:
        ShellExecuteW(nullptr, L"open", L"https://github.com/phevyy/phevy_battery", nullptr, nullptr, SW_SHOWNORMAL);
        return;
    case kActExpand:
        if (!devOk) return;
        CloseEdit();
        g_expanded = g_expanded == g_devices[dev].key ? std::string() : g_devices[dev].key;
        Redraw();
        return;
    case kActShow:
        if (devOk) SetHiddenOnTaskbar(g_devices[dev].key, !HiddenOnTaskbar(g_devices[dev].key));
        break;
    case kActPin:
        if (devOk) SetPinned(g_devices[dev].key, !Pinned(g_devices[dev].key));
        break;
    case kActMute:
        if (devOk) SetMuted(g_devices[dev].key, !Muted(g_devices[dev].key));
        break;
    case kActDevLow:
        if (devOk)
        {
            const int low = DeviceLowPercent(g_devices[dev].key);
            // Default <-> 5 <-> 10 ... 50
            SetDeviceLowPercent(g_devices[dev].key, std::clamp(low + (h.arg % 2 ? 5 : -5), 0, 50));
        }
        break;
    case kActName:
        if (g_edit)
        {
            SetFocus(g_edit);
            SendMessageW(g_edit, EM_SETSEL, 0, -1);
        }
        return;
    case kActNone:
    case kActPage: return;
    }
    Save(v);
    SetThemeMode(v.theme);
    ApplyTitleBarTheme();
    PostMessageW(g_owner, g_changedMsg, kChanged, 0);
    Redraw();
}

int HitTest(LPARAM lp)
{
    float x = (float)(short)LOWORD(lp), y = (float)(short)HIWORD(lp);
    // Later entries are drawn on top (segment buttons inside a row): search from the end.
    for (int i = (int)g_hot.size() - 1; i >= 0; --i)
        if (g_hot[i].r.Contains(x, y)) return i;
    return -1;
}

void ClampScroll()
{
    RECT rc;
    GetClientRect(g_wnd, &rc);
    const float max = std::max(0.0f, g_contentH - rc.bottom);
    g_scroll = std::clamp(g_scroll, 0.0f, max);
    g_scrollTarget = std::clamp(g_scrollTarget, 0.0f, max);
}

// Keyboard: move the focus ring through the controls in drawing order, scrolling it into view.
void MoveFocus(int step)
{
    const int n = (int)g_hot.size();
    if (!n) return;
    int at = -1;
    for (int i = 0; i < n; ++i)
        if (g_hot[i].act == g_focusAct && g_hot[i].arg == g_focusArg) at = i;
    at = at < 0 ? (step > 0 ? 0 : n - 1) : (at + step + n) % n;
    g_focusAct = g_hot[at].act;
    g_focusArg = g_hot[at].arg;
    if (g_focusAct != kActPage)
    {
        RECT rc;
        GetClientRect(g_wnd, &rc);
        const RectF &r = g_hot[at].r;
        if (r.Y <= S(kTop + 4)) g_scroll -= S(80);
        else if (r.Y + r.Height > rc.bottom - S(8)) g_scroll += r.Y + r.Height - rc.bottom + S(24);
        g_scrollTarget = g_scroll;
        ClampScroll();
    }
    InvalidateRect(g_wnd, nullptr, FALSE);
}

void SizeWindow()
{
    UpdateScale();
    MONITORINFO mi{sizeof mi};
    GetMonitorInfoW(MonitorFromWindow(g_wnd, MONITOR_DEFAULTTONEAREST), &mi);
    int maxH = (mi.rcWork.bottom - mi.rcWork.top) - (int)S(48);
    RECT r{0, 0, (int)S(kWidth), std::min((int)S(kHeight), maxH)};
    AdjustWindowRectEx(&r, GetWindowLongW(g_wnd, GWL_STYLE), FALSE, GetWindowLongW(g_wnd, GWL_EXSTYLE));
    int w = r.right - r.left, h = r.bottom - r.top;
    int x = mi.rcWork.left + ((mi.rcWork.right - mi.rcWork.left) - w) / 2;
    int y = mi.rcWork.top + ((mi.rcWork.bottom - mi.rcWork.top) - h) / 2;
    SetWindowPos(g_wnd, nullptr, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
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
        PlaceEdit();
        if (g_moving) // the next frame, at the screen's next refresh; input still comes first
        {
            if (FAILED(DwmFlush())) Sleep(10);
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_CTLCOLOREDIT:
    {
        const Theme t = CurrentTheme();
        const COLORREF back = RGB(t.track.GetR(), t.track.GetG(), t.track.GetB());
        if (g_editBrush) DeleteObject(g_editBrush);
        g_editBrush = CreateSolidBrush(back);
        SetBkColor((HDC)wp, back);
        SetTextColor((HDC)wp, RGB(t.text.GetR(), t.text.GetG(), t.text.GetB()));
        return (LRESULT)g_editBrush;
    }
    case WM_COMMAND:
        if ((HWND)lp == g_edit && HIWORD(wp) == EN_KILLFOCUS) CommitName();
        return 0;
    case WM_MOUSEMOVE:
    case WM_MOUSELEAVE:
    {
        const int h = msg == WM_MOUSEMOVE ? HitTest(lp) : -1;
        const Act act = h >= 0 ? g_hot[h].act : kActNone;
        const int arg = h >= 0 ? g_hot[h].arg : 0;
        g_hover = h;
        if (act != g_hoverAct || arg != g_hoverArg)
        {
            // The tabs are drawn every frame; anything else needs its layer again.
            const bool layers = (act != kActNone && act != kActPage) || (g_hoverAct != kActNone && g_hoverAct != kActPage);
            g_hoverAct = act;
            g_hoverArg = arg;
            if (layers) g_pageDirty = true;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        if (msg == WM_MOUSEMOVE)
        {
            TRACKMOUSEEVENT tme{sizeof tme, TME_LEAVE, hwnd, 0};
            TrackMouseEvent(&tme);
        }
        return 0;
    }
    case WM_SETCURSOR:
        if ((HWND)wp == hwnd && LOWORD(lp) == HTCLIENT)
        {
            SetCursor(LoadCursor(nullptr, g_hover >= 0 ? IDC_HAND : IDC_ARROW));
            return TRUE;
        }
        break;
    case WM_LBUTTONDOWN:
        SetFocus(hwnd);
        g_focusAct = kActNone;
        g_pressed = HitTest(lp);
        SetCapture(hwnd);
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case WM_LBUTTONUP:
    {
        ReleaseCapture();
        int h = HitTest(lp);
        if (h >= 0 && h == g_pressed)
        {
            Hot hot = g_hot[h];
            Activate(hot);
        }
        g_pressed = -1;
        return 0;
    }
    case WM_MOUSEWHEEL:
        g_scrollTarget -= GET_WHEEL_DELTA_WPARAM(wp) / 120.0f * S(90);
        ClampScroll();
        if (g_hoverAct != kActNone && g_hoverAct != kActPage) g_pageDirty = true; // drop the highlight
        g_hover = -1;
        g_hoverAct = kActNone;
        g_hoverArg = 0;
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case WM_KEYDOWN:
    {
        const bool ctrl = GetKeyState(VK_CONTROL) < 0, shift = GetKeyState(VK_SHIFT) < 0;
        if (wp == VK_ESCAPE) DestroyWindow(hwnd);
        else if (wp == VK_NEXT || (ctrl && wp == VK_TAB && !shift)) SetPage(g_page + 1);
        else if (wp == VK_PRIOR || (ctrl && wp == VK_TAB)) SetPage(g_page - 1);
        else if (wp == VK_TAB) MoveFocus(shift ? -1 : 1);
        else if (wp == VK_DOWN || wp == VK_RIGHT) MoveFocus(1);
        else if (wp == VK_UP || wp == VK_LEFT) MoveFocus(-1);
        else if (wp == VK_RETURN || wp == VK_SPACE)
        {
            for (const Hot &h : g_hot)
                if (h.act == g_focusAct && h.arg == g_focusArg)
                {
                    Hot hot = h;
                    Activate(hot);
                    break;
                }
        }
        return 0;
    }
    case WM_DPICHANGED:
    {
        const RECT *r = (const RECT *)lp;
        CloseEdit();
        SetWindowPos(hwnd, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
        g_scale = HIWORD(wp) / 96.0f;
        SizeWindow();
        Redraw();
        return 0;
    }
    case WM_SETTINGCHANGE:
        ApplyTitleBarTheme();
        Redraw();
        return 0;
    case WM_CLOSE: CloseEdit(); break;
    case WM_DESTROY:
        g_wnd = g_edit = nullptr;
        g_frame.Free();
        g_header.Free();
        g_pageLayer.Free();
        g_pageHot.clear();
        g_hoverAct = kActNone;
        g_hoverArg = 0;
        g_contentH = 0;
        g_dirty = true;
        g_headerMoving = g_pageMoving = false;
        g_hot.clear();
        g_hover = g_pressed = -1;
        g_scroll = g_scrollTarget = 0;
        g_anim.clear();
        g_focusAct = kActNone;
        if (g_editFont) DeleteObject(g_editFont);
        if (g_editBrush) DeleteObject(g_editBrush);
        g_editFont = nullptr;
        g_editBrush = nullptr;
        // The window is closed: give its memory back.
        SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace

bool Init(HINSTANCE inst, HWND owner, UINT changedMsg)
{
    g_inst = inst;
    g_owner = owner;
    g_changedMsg = changedMsg;
    WNDCLASSEXW wc{sizeof wc};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));
    wc.hIconSm = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON),
                                   GetSystemMetrics(SM_CYSMICON), 0);
    wc.lpszClassName = kClass;
    return RegisterClassExW(&wc) != 0;
}

void Show(const std::vector<Device> &devices, int64_t now)
{
    g_devices = devices;
    g_now = now;
    if (!g_wnd)
    {
        g_page = kGeneral;
        // Windows' own "show animations" switch turns the motion off.
        BOOL animate = TRUE;
        SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animate, 0);
        g_motion = animate != FALSE;
        g_anim.clear();
        g_wnd = CreateWindowExW(0, kClass, tx(L"Phevy Battery — Ayarlar", L"Phevy Battery — Settings").c_str(),
                                WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT,
                                400, 400, nullptr, nullptr, g_inst, nullptr);
        if (!g_wnd) return;
        ApplyTitleBarTheme();
        SizeWindow();
    }
    ShowWindow(g_wnd, IsIconic(g_wnd) ? SW_RESTORE : SW_SHOW);
    SetForegroundWindow(g_wnd);
    Redraw();
}

void UpdateDevices(const std::vector<Device> &devices, int64_t now)
{
    if (!g_wnd) return;
    g_devices = devices;
    g_now = now;
    Redraw();
}

} // namespace settings
