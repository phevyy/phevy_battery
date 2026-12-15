#include "settings.h"

#include <dwmapi.h>
#include <gdiplus.h>
#include <shellscalingapi.h>

#include <algorithm>
#include <cmath>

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

const int kMinuteSteps[] = {15, 30, 45, 60, 90, 120, 180};
const int kPollChoices[] = {2, 5, 10, 15};

DWORD GetDw(const wchar_t *name, DWORD def)
{
    DWORD v = def, size = sizeof v;
    if (RegGetValueW(HKEY_CURRENT_USER, kKey, name, RRF_RT_REG_DWORD, nullptr, &v, &size) != ERROR_SUCCESS) return def;
    return v;
}

void SetDw(const wchar_t *name, DWORD v) { RegSetKeyValueW(HKEY_CURRENT_USER, kKey, name, REG_DWORD, &v, sizeof v); }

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
    v.percentFirst = GetDw(L"PercentFirst", turkish ? 1 : 0) != 0;
    v.lowPercent = std::clamp((int)GetDw(L"LowPercent", 15), 5, 50);
    v.lowMinutes = std::clamp((int)GetDw(L"LowMinutes", 60), 15, 180);
    v.limit80 = GetDw(L"Limit80", 0) != 0;
    v.pollMinutes = std::clamp((int)GetDw(L"PollMinutes", 5), 2, 15);
    v.widgetStyle = std::clamp((int)GetDw(L"WidgetStyle", 0), 0, 3);
    v.connBadge = GetDw(L"ConnBadge", 1) != 0;
    v.autoUpdate = GetDw(L"AutoUpdate", 1) != 0;
    return v;
}

void Save(const Values &v)
{
    if (v.autostart != AutostartOn()) SetAutostart(v.autostart);
    SetDw(L"Language", v.language);
    SetDw(L"Notify", v.notify);
    SetDw(L"Taskbar", v.taskbar);
    SetDw(L"PercentFirst", v.percentFirst);
    SetDw(L"LowPercent", v.lowPercent);
    SetDw(L"LowMinutes", v.lowMinutes);
    SetDw(L"Limit80", v.limit80);
    SetDw(L"PollMinutes", v.pollMinutes);
    SetDw(L"WidgetStyle", v.widgetStyle);
    SetDw(L"ConnBadge", v.connBadge);
    SetDw(L"AutoUpdate", v.autoUpdate);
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

// ---- window -------------------------------------------------------------------------------------------

namespace {

const wchar_t kClass[] = L"PhevyBatterySettings";
constexpr float kWidth = 480, kPad = 24, kRowH = 58, kRadius = 10;

enum Act
{
    kActNone,
    kActLanguage,   // arg 0 = automatic, 1 = Turkish, 2 = English
    kActAutostart,
    kActNotify,
    kActTaskbar,
    kActPercent,    // arg 0 = "%50", 1 = "50%"
    kActStyle,      // arg = widget::Style
    kActBadge,
    kActAutoUpdate,
    kActLowPercent, // arg -1 / +1
    kActLowMinutes, // arg -1 / +1
    kActLimit80,
    kActPoll,       // arg = index in kPollChoices
    kActDevice,     // arg = index in g_devices
};

struct Hot
{
    RectF r;
    Act act;
    int arg;
};

HINSTANCE g_inst = nullptr;
HWND g_owner = nullptr, g_wnd = nullptr;
UINT g_changedMsg = 0;
std::vector<Device> g_devices;
int64_t g_now = 0;
float g_scale = 1;
float g_scroll = 0, g_contentH = 0;
std::vector<Hot> g_hot;
int g_hover = -1, g_pressed = -1;

float S(float v) { return v * g_scale; }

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

void AddHot(const RectF &r, Act act, int arg = 0)
{
    RectF shifted(r.X, r.Y - g_scroll, r.Width, r.Height);
    g_hot.push_back({shifted, act, arg});
}

bool IsHover(Act act, int arg)
{
    return g_hover >= 0 && g_hover < (int)g_hot.size() && g_hot[g_hover].act == act && g_hot[g_hover].arg == arg;
}

void Toggle(Ctx &c, float right, float cy, bool on, Act act, int arg = 0)
{
    RectF r(right - S(44), cy - S(11), S(44), S(22));
    bool hover = IsHover(act, arg);
    if (on)
    {
        FillRound(c.g, r, S(11), hover ? WithAlpha(c.t.blue, 220) : c.t.blue);
        SolidBrush knob(Color(255, 255, 255, 255));
        c.g.FillEllipse(&knob, r.X + r.Width - S(19), r.Y + S(3), S(16), S(16));
    }
    else
    {
        FillRound(c.g, r, S(11), hover ? c.t.hover : c.t.track);
        GraphicsPath p;
        RoundRectPath(p, r, S(11));
        Pen border(WithAlpha(c.t.sub, 150), S(1.2f));
        c.g.DrawPath(&border, &p);
        SolidBrush knob(c.t.sub);
        c.g.FillEllipse(&knob, r.X + S(4), r.Y + S(4), S(14), S(14));
    }
    // The whole row toggles, not just the switch.
    AddHot(RectF(c.x - S(16), cy - S(kRowH / 2), c.w + S(32), S(kRowH)), act, arg);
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
    FillRound(c.g, box, S(8), c.t.track);
    float x = box.X + S(2);
    for (size_t i = 0; i < opts.size(); ++i)
    {
        RectF seg(x, box.Y + S(2), widths[i], box.Height - S(4));
        bool sel = (int)i == selected;
        if (sel) FillRound(c.g, seg, S(6), c.t.blue);
        else if (IsHover(act, (int)i)) FillRound(c.g, seg, S(6), c.t.hover);
        Text(c.g, opts[i], font, sel ? Color(255, 255, 255, 255) : c.t.text, seg, StringAlignmentCenter,
             StringAlignmentCenter);
        AddHot(seg, act, (int)i);
        x += widths[i];
    }
}

void Stepper(Ctx &c, float right, float cy, const std::wstring &value, Act act, bool canDown, bool canUp)
{
    Font sign(&c.f.semi, S(16), FontStyleRegular, UnitPixel);
    Font val(&c.f.semi, S(14), FontStyleRegular, UnitPixel);
    RectF plus(right - S(32), cy - S(16), S(32), S(32));
    RectF text(plus.X - S(78), cy - S(16), S(78), S(32));
    RectF minus(text.X - S(32), cy - S(16), S(32), S(32));
    auto button = [&](const RectF &r, const wchar_t *label, int arg, bool enabled) {
        FillRound(c.g, r, S(8), enabled && IsHover(act, arg) ? c.t.hover : c.t.track);
        Text(c.g, label, sign, enabled ? c.t.text : WithAlpha(c.t.sub, 120), r, StringAlignmentCenter,
             StringAlignmentCenter);
        if (enabled) AddHot(r, act, arg);
    };
    button(minus, L"−", -1, canDown);
    Text(c.g, value, val, c.t.text, text, StringAlignmentCenter, StringAlignmentCenter);
    button(plus, L"+", +1, canUp);
}

// Title and description on the left of a row.
void RowText(Ctx &c, float y, const std::wstring &title, const std::wstring &desc, float controlW)
{
    Font tf(&c.f.ui, S(14), FontStyleRegular, UnitPixel);
    Font df(&c.f.ui, S(12), FontStyleRegular, UnitPixel);
    float w = c.w - controlW - S(12);
    if (desc.empty()) Text(c.g, title, tf, c.t.text, RectF(c.x, y, w, S(kRowH)), StringAlignmentNear, StringAlignmentCenter);
    else
    {
        Text(c.g, title, tf, c.t.text, RectF(c.x, y + S(11), w, S(19)));
        Text(c.g, desc, df, c.t.sub, RectF(c.x, y + S(31), w, S(17)));
    }
}

void Separator(Ctx &c, float y)
{
    Pen p(WithAlpha(c.t.border, 200), 1);
    c.g.DrawLine(&p, c.x, y, c.x + c.w, y);
}

// A titled card; `rows` draws the rows and returns the card's height.
template <class F> float Section(Graphics &g, const Theme &t, const Fonts &f, float y, const std::wstring &title, F rows)
{
    Font sf(&f.semi, S(12.5f), FontStyleRegular, UnitPixel);
    Text(g, title, sf, t.sub, RectF(S(kPad) + S(4), y, S(kWidth), S(18)));
    y += S(26);
    RectF card(S(kPad), y, S(kWidth) - 2 * S(kPad), 0);
    // Rows are drawn after the card background: draw them into a recording pass to know the height.
    float h = rows(nullptr, card);
    card.Height = h;
    FillRound(g, card, S(kRadius), t.card);
    {
        GraphicsPath p;
        RoundRectPath(p, card, S(kRadius));
        Pen border(t.border, 1);
        g.DrawPath(&border, &p);
    }
    Ctx c{g, t, f, card.X + S(16), card.Width - S(32)};
    rows(&c, card);
    return y + h + S(22);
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
        Fonts f;
        SolidBrush bg(t.bg);
        g.FillRectangle(&bg, 0, 0, W, H);
        g.TranslateTransform(0, -g_scroll);
        g_hot.clear();
        Values v = Load();

        Font title(&f.semi, S(22), FontStyleRegular, UnitPixel);
        Font sub(&f.ui, S(12.5f), FontStyleRegular, UnitPixel);
        // The window title follows the language too.
        std::wstring caption = tx(L"Phevy Battery — Ayarlar", L"Phevy Battery — Settings");
        wchar_t current[128];
        GetWindowTextW(hwnd, current, 128);
        if (caption != current) SetWindowTextW(hwnd, caption.c_str());
        Text(g, tx(L"Ayarlar", L"Settings"), title, t.text, RectF(S(kPad), S(20), S(300), S(30)));
        Text(g, tx(L"Değişiklikler anında uygulanır · Phevy Battery ", L"Changes apply right away · Phevy Battery ") +
                    Widen(APP_VERSION_STR),
             sub, t.sub, RectF(S(kPad), S(52), S(400), S(18)));
        float y = S(92);

        // Each section's rows: called once with c == nullptr to measure, then to draw.
        y = Section(g, t, f, y, tx(L"Genel", L"General"), [&](Ctx *c, const RectF &card) {
            if (c)
            {
                float ry = card.Y;
                // Named in both languages, so it can be found whichever language is on.
                RowText(*c, ry, L"Dil · Language", tx(L"Otomatik = Windows dili", L"Auto follows Windows"), S(230));
                Segmented(*c, c->x + c->w, ry + S(kRowH / 2), {tx(L"Otomatik", L"Auto"), L"Türkçe", L"English"},
                          v.language, kActLanguage);
                Separator(*c, ry + S(kRowH));
                ry += S(kRowH);
                RowText(*c, ry, tx(L"Windows ile başlat", L"Start with Windows"),
                        tx(L"Oturum açınca tepside hazır olur", L"Ready in the tray when you sign in"), S(60));
                Toggle(*c, c->x + c->w, ry + S(kRowH / 2), v.autostart, kActAutostart);
                Separator(*c, ry + S(kRowH));
                ry += S(kRowH);
                RowText(*c, ry, tx(L"Bildirimler", L"Notifications"),
                        tx(L"Düşük pil, doldu ve pil koruma uyarıları", L"Low battery, fully charged and battery care"), S(60));
                Toggle(*c, c->x + c->w, ry + S(kRowH / 2), v.notify, kActNotify);
                Separator(*c, ry + S(kRowH));
                ry += S(kRowH);
                RowText(*c, ry, tx(L"Güncellemeleri denetle", L"Check for updates"),
                        tx(L"Günde bir kez GitHub'a sorar; kişisel bilgi gönderilmez",
                           L"Asks GitHub once a day; nothing personal is sent"), S(60));
                Toggle(*c, c->x + c->w, ry + S(kRowH / 2), v.autoUpdate, kActAutoUpdate);
            }
            return S(4 * kRowH);
        });

        const float devRowH = 54;
        const float previewH = 88;
        y = Section(g, t, f, y, tx(L"Görünüm", L"Appearance"), [&](Ctx *c, const RectF &card) {
            float h = S(previewH) + S(3 * kRowH);
            if (!c) return h;
            float ry = card.Y;
            DrawPreview(g, t, f, v, RectF(c->x, ry + S(14), c->w, S(previewH - 22)));
            Separator(*c, ry + S(previewH));
            ry += S(previewH);
            RowText(*c, ry, tx(L"Stil", L"Style"), L"", S(300));
            Segmented(*c, c->x + c->w, ry + S(kRowH / 2),
                      {tx(L"Klasik", L"Classic"), tx(L"Kompakt", L"Compact"), tx(L"Halka", L"Ring"), tx(L"Pil", L"Battery")},
                      v.widgetStyle, kActStyle);
            Separator(*c, ry + S(kRowH));
            ry += S(kRowH);
            RowText(*c, ry, tx(L"Yüzde biçimi", L"Percent style"),
                    tx(L"Panelde, kartta ve bildirimlerde de", L"Also in the panel, card and notifications"), S(130));
            Segmented(*c, c->x + c->w, ry + S(kRowH / 2), {L"%50", L"50%"}, v.percentFirst ? 0 : 1, kActPercent);
            Separator(*c, ry + S(kRowH));
            ry += S(kRowH);
            RowText(*c, ry, tx(L"Bağlantı rozeti", L"Connection badge"),
                    tx(L"İkonun köşesinde Bluetooth / alıcı işareti", L"Bluetooth / receiver mark on the icon"), S(60));
            Toggle(*c, c->x + c->w, ry + S(kRowH / 2), v.connBadge, kActBadge);
            return h;
        });

        y = Section(g, t, f, y, tx(L"Görev çubuğu", L"Taskbar"), [&](Ctx *c, const RectF &card) {
            float h = S(kRowH) + S(34) + S(std::max<size_t>(1, g_devices.size()) * devRowH);
            if (!c) return h;
            float ry = card.Y;
            RowText(*c, ry, tx(L"Görev çubuğunda göster", L"Show on the taskbar"),
                    tx(L"Saatin solunda cihazlar ve yüzdeleri", L"Devices and their levels next to the clock"), S(60));
            Toggle(*c, c->x + c->w, ry + S(kRowH / 2), v.taskbar, kActTaskbar);
            Separator(*c, ry + S(kRowH));
            ry += S(kRowH);
            Font cap(&f.semi, S(12), FontStyleRegular, UnitPixel);
            Text(g, tx(L"Görev çubuğunda görünecek cihazlar", L"Devices shown on the taskbar"), cap, t.sub, RectF(c->x, ry + S(12), c->w, S(16)));
            ry += S(34);
            if (g_devices.empty())
            {
                Font df(&f.ui, S(12.5f), FontStyleRegular, UnitPixel);
                Text(g, tx(L"Henüz cihaz yok", L"No devices yet"), df, t.sub, RectF(c->x, ry, c->w, S(devRowH)), StringAlignmentNear,
                     StringAlignmentCenter);
                return h;
            }
            for (size_t i = 0; i < g_devices.size(); ++i)
            {
                const Device &d = g_devices[i];
                RectF ic(c->x, ry + S(11), S(32), S(32));
                SolidBrush icBg(WithAlpha(d.connected ? t.blue : t.sub, 40));
                g.FillEllipse(&icBg, ic);
                Font glyph(&f.icons, S(15), FontStyleRegular, UnitPixel);
                Text(g, KindGlyph(d.kind), glyph, d.connected ? t.blue : t.sub, ic, StringAlignmentCenter,
                     StringAlignmentCenter);
                Font nf(&f.ui, S(13.5f), FontStyleRegular, UnitPixel);
                Font df(&f.ui, S(11.5f), FontStyleRegular, UnitPixel);
                float tx = c->x + S(44), tw = c->w - S(44) - S(60);
                Text(g, Widen(d.name), nf, t.text, RectF(tx, ry + S(9), tw, S(19)));
                std::wstring state = ViaText(d.via) + L" · " +
                                     (d.connected ? ::tx(L"bağlı", L"connected")
                                                  : ::tx(L"son görülme ", L"last seen ") + FormatAgo(g_now - d.lastSeen));
                Text(g, state, df, t.sub, RectF(tx, ry + S(29), tw, S(16)));
                Ctx dc{g, t, f, c->x, c->w};
                Toggle(dc, c->x + c->w, ry + S(devRowH / 2), !HiddenOnTaskbar(d.key), kActDevice, (int)i);
                // the device row is shorter than kRowH: fix the row hot area
                g_hot.back().r = RectF(c->x - S(16), ry - g_scroll, c->w + S(32), S(devRowH));
                if (i + 1 < g_devices.size()) Separator(*c, ry + S(devRowH));
                ry += S(devRowH);
            }
            return h;
        });

        y = Section(g, t, f, y, tx(L"Uyarılar", L"Alerts"), [&](Ctx *c, const RectF &card) {
            if (c)
            {
                float ry = card.Y;
                RowText(*c, ry, tx(L"Düşük pil uyarısı", L"Low battery alert"),
                        tx(L"Pil bu seviyeye inince", L"When the battery gets this low"), S(150));
                Stepper(*c, c->x + c->w, ry + S(kRowH / 2), FormatPercent(v.lowPercent), kActLowPercent,
                        v.lowPercent > 5, v.lowPercent < 50);
                Separator(*c, ry + S(kRowH));
                ry += S(kRowH);
                RowText(*c, ry, tx(L"Kalan süre uyarısı", L"Remaining time alert"),
                        tx(L"Tahmini kullanım bu kadar kalınca", L"When this much use is predicted to be left"), S(150));
                Stepper(*c, c->x + c->w, ry + S(kRowH / 2), FormatHours(v.lowMinutes / 60.0), kActLowMinutes,
                        v.lowMinutes > kMinuteSteps[0], v.lowMinutes < kMinuteSteps[6]);
                Separator(*c, ry + S(kRowH));
                ry += S(kRowH);
                RowText(*c, ry, tx(L"Pil koruma", L"Battery care"),
                        tx(L"Şarjda %80'e gelince hatırlat — pil ömrünü uzatır",
                           L"Remind me at 80% while charging — the battery lasts longer"), S(60));
                Toggle(*c, c->x + c->w, ry + S(kRowH / 2), v.limit80, kActLimit80);
            }
            return S(3 * kRowH);
        });

        y = Section(g, t, f, y, tx(L"Okuma", L"Reading"), [&](Ctx *c, const RectF &card) {
            if (c)
            {
                // Only the engine follows this interval; Bluetooth headsets are read every minute and on connect.
                RowText(*c, card.Y, tx(L"Okuma aralığı", L"Read interval"), tx(L"Dongle'lı cihazlar için", L"For dongle devices"), S(220));
                int sel = 1;
                for (int i = 0; i < 4; ++i)
                    if (kPollChoices[i] == v.pollMinutes) sel = i;
                Segmented(*c, c->x + c->w, card.Y + S(kRowH / 2), {FormatHours(2 / 60.0), FormatHours(5 / 60.0), FormatHours(10 / 60.0), FormatHours(15 / 60.0)}, sel, kActPoll);
            }
            return S(kRowH);
        });
        g_contentH = y;
    }
    BitBlt(hdc, 0, 0, W, H, mem, 0, 0, SRCCOPY);
    SelectObject(mem, old);
    DeleteObject(bmp);
    DeleteDC(mem);
}

void Activate(const Hot &h)
{
    Values v = Load();
    switch (h.act)
    {
    case kActLanguage:
    {
        v.language = std::clamp(h.arg, 0, 2);
        // Each language's usual percent style; the user can still pick the other one.
        v.percentFirst = v.language == 1 || (v.language == 0 && SystemLanguage() == Lang::Tr);
        break;
    }
    case kActAutostart: v.autostart = !v.autostart; break;
    case kActNotify: v.notify = !v.notify; break;
    case kActTaskbar: v.taskbar = !v.taskbar; break;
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
    case kActDevice:
        if (h.arg >= 0 && h.arg < (int)g_devices.size())
            SetHiddenOnTaskbar(g_devices[h.arg].key, !HiddenOnTaskbar(g_devices[h.arg].key));
        break;
    case kActNone: return;
    }
    Save(v);
    PostMessageW(g_owner, g_changedMsg, 0, 0);
    InvalidateRect(g_wnd, nullptr, FALSE);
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
    g_scroll = std::clamp(g_scroll, 0.0f, std::max(0.0f, g_contentH - rc.bottom));
}

void SizeToContent()
{
    UpdateScale();
    // Measure once off-screen to learn the content height.
    HDC dc = GetDC(g_wnd);
    HDC mem = CreateCompatibleDC(dc);
    HBITMAP bmp = CreateCompatibleBitmap(dc, 1, 1);
    HGDIOBJ old = SelectObject(mem, bmp);
    Paint(g_wnd, mem);
    SelectObject(mem, old);
    DeleteObject(bmp);
    DeleteDC(mem);
    ReleaseDC(g_wnd, dc);

    MONITORINFO mi{sizeof mi};
    GetMonitorInfoW(MonitorFromWindow(g_wnd, MONITOR_DEFAULTTONEAREST), &mi);
    int maxH = (mi.rcWork.bottom - mi.rcWork.top) - (int)S(80);
    RECT r{0, 0, (int)S(kWidth), std::min((int)std::ceil(g_contentH), maxH)};
    AdjustWindowRectEx(&r, GetWindowLongW(g_wnd, GWL_STYLE), FALSE, GetWindowLongW(g_wnd, GWL_EXSTYLE));
    int w = r.right - r.left, h = r.bottom - r.top;
    int x = mi.rcWork.left + ((mi.rcWork.right - mi.rcWork.left) - w) / 2;
    int y = mi.rcWork.top + ((mi.rcWork.bottom - mi.rcWork.top) - h) / 2;
    SetWindowPos(g_wnd, nullptr, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
    ClampScroll();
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
        int h = HitTest(lp);
        if (h != g_hover)
        {
            g_hover = h;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        TRACKMOUSEEVENT tme{sizeof tme, TME_LEAVE, hwnd, 0};
        TrackMouseEvent(&tme);
        return 0;
    }
    case WM_MOUSELEAVE:
        if (g_hover >= 0)
        {
            g_hover = -1;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT)
        {
            SetCursor(LoadCursor(nullptr, g_hover >= 0 ? IDC_HAND : IDC_ARROW));
            return TRUE;
        }
        break;
    case WM_LBUTTONDOWN:
        g_pressed = HitTest(lp);
        SetCapture(hwnd);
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
        g_scroll -= GET_WHEEL_DELTA_WPARAM(wp) / 120.0f * S(60);
        ClampScroll();
        g_hover = -1;
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) DestroyWindow(hwnd);
        return 0;
    case WM_DPICHANGED:
    {
        const RECT *r = (const RECT *)lp;
        SetWindowPos(hwnd, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
        g_scale = HIWORD(wp) / 96.0f;
        SizeToContent();
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    }
    case WM_SETTINGCHANGE:
        ApplyTitleBarTheme();
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case WM_DESTROY:
        g_wnd = nullptr;
        g_hot.clear();
        g_hover = g_pressed = -1;
        g_scroll = 0;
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
        g_wnd = CreateWindowExW(0, kClass, tx(L"Phevy Battery — Ayarlar", L"Phevy Battery — Settings").c_str(),
                                WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, CW_USEDEFAULT, CW_USEDEFAULT,
                                400, 400, nullptr, nullptr, g_inst, nullptr);
        if (!g_wnd) return;
        ApplyTitleBarTheme();
        SizeToContent();
    }
    ShowWindow(g_wnd, IsIconic(g_wnd) ? SW_RESTORE : SW_SHOW);
    SetForegroundWindow(g_wnd);
    InvalidateRect(g_wnd, nullptr, FALSE);
}

void UpdateDevices(const std::vector<Device> &devices, int64_t now)
{
    if (!g_wnd) return;
    bool resize = devices.size() != g_devices.size();
    g_devices = devices;
    g_now = now;
    if (resize) SizeToContent();
    InvalidateRect(g_wnd, nullptr, FALSE);
}

} // namespace settings
