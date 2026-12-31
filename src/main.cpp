// Phevy Battery: battery levels, remaining-time predictions and battery health for wireless mice and
// headsets (2.4 GHz dongle and Bluetooth), from the system tray.
//
// Built to stay out of the way: no polling loop of its own, one engine run every 5 minutes at idle
// priority (or none at all while BatteryHub is running), Windows "efficiency mode" (EcoQoS) for this
// process, and no work at all while the PC sleeps.
#include <windows.h>
#include <cfgmgr32.h>
#include <shellapi.h>
#include <dbt.h>
#include <gdiplus.h>

#include <algorithm>
#include <ctime>
#include <map>
#include <memory>
#include <set>

#include "analytics.h"
#include "bluetooth.h"
#include "draw.h"
#include "history.h"
#include "log.h"
#include "menu.h"
#include "hovercard.h"
#include "panel.h"
#include "report.h"
#include "settings.h"
#include "simulate.h"
#include "source.h"
#include "taskbar.h"
#include "text.h"
#include "update.h"
#include "widget.h"
#include "version.h"

namespace {

const wchar_t kHostClass[] = L"PhevyBatteryHost";

constexpr UINT WM_TRAY = WM_APP + 1;
constexpr UINT WM_POLL_DONE = WM_APP + 2;
constexpr UINT WM_SHOW_PANEL = WM_APP + 3; // from a second instance
constexpr UINT WM_WIDGET_CLICK = WM_APP + 4; // taskbar widget: wParam 0 = left, 1 = right
constexpr UINT WM_WIDGET_HOVER = WM_APP + 5; // taskbar widget: wParam = device index or -1
constexpr UINT WM_SETTINGS_CHANGED = WM_APP + 6;
constexpr UINT WM_UPDATE_CHECKED = WM_APP + 7;    // lParam: update::Release*, wParam: 1 = asked by the user
constexpr UINT WM_UPDATE_DOWNLOADED = WM_APP + 8; // lParam: Download* (installer path or error)
constexpr UINT kTrayId = 1;
// kTimerPoll ticks every minute: it reads BatteryHub's snapshot when BatteryHub runs (~1 ms) and runs the
// engine when the last engine run is 5 minutes old (1 minute while a receiver device is charging or low). kTimerSoon runs the engine once (after sign-in or
// wake-up); kTimerDevice runs it a few seconds after devices come or go (debounced).
constexpr UINT_PTR kTimerPoll = 1, kTimerSoon = 2, kTimerDevice = 3, kTimerFast = 4, kTimerListen = 5;
constexpr UINT kTickMs = 60 * 1000;
constexpr UINT kDeviceSettleMs = 4 * 1000; // Windows needs a moment to get a headset's battery level
constexpr UINT kListenPauseMs = 2000;      // after another mouse moved, while waiting for a sleeping one
constexpr UINT kFastCheckMs = 500;         // what Windows itself knows (Bluetooth, USB), to react to a change at once
constexpr int64_t kDeviceGapSec = 20;      // at least this long between two reads caused by device changes
constexpr unsigned kEngineTimeoutMs = 45 * 1000;

enum Cmd : UINT
{
    kCmdShow = 100,
    kCmdSettings,
    kCmdUpdate,      // install the available update
    kCmdCheckUpdate, // look for one now
    kCmdOpenData,
    kCmdReport,      // "my device is missing"
    kCmdAbout,
    kCmdExit,
};

HINSTANCE g_inst;
HWND g_host, g_panel;
UINT g_taskbarCreated;
std::unique_ptr<history::Store> g_store;
panel::Model g_model;
bool g_demo = false;
std::set<std::string> g_btSeen; // devices our Bluetooth reader has listed in this run
std::set<std::string> g_usbSeen, g_unplugged; // devices whose USB receiver was seen plugged in / then pulled
int64_t g_lastEngine = 0;     // last successful engine run
int64_t g_engineStarted = 0;  // when the last engine run began: the read interval counts from here
bool g_startupDelay = false;  // waiting for the first read after sign-in
HDEVNOTIFY g_devNotify = nullptr;
bool g_polling = false;
int64_t g_lastPoll = 0;
source::Kind g_lastKind = source::Kind::None;
std::wstring g_lastError;
HICON g_trayIcon = nullptr;
std::vector<std::string> g_widgetKeys; // device key of each taskbar widget item

struct AlertState
{
    bool low = false, full = false, limit = false;
    int64_t lowAt = 0; // when the low-battery notification was last shown
};
std::map<std::string, AlertState> g_alerts;

int64_t Now() { return (int64_t)time(nullptr); }

std::wstring ExeDir()
{
    wchar_t buf[MAX_PATH];
    DWORD n = GetModuleFileNameW(nullptr, buf, MAX_PATH);
    std::wstring p(buf, n);
    return p.substr(0, p.find_last_of(L'\\'));
}

std::wstring DataDir()
{
    wchar_t buf[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", buf, MAX_PATH);
    std::wstring base = n && n < MAX_PATH ? std::wstring(buf) : ExeDir();
    CreateDirectoryW((base + L"\\PhevyBattery").c_str(), nullptr);
    return base + L"\\PhevyBattery";
}

// ---- settings -------------------------------------------------------------------------------------------

settings::Values g_settings; // cached; reloaded when the settings window changes something
update::Release g_update;  // the latest release seen on GitHub
bool g_updateBusy = false; // a check or a download is running
bool g_updateTest = false; // --update-test: act as version 0.0.0, verify the download, do not install
bool g_updateBadHash = false; // --update-test-badhash: expect a wrong checksum (the download must be refused)

std::string CurrentVersion() { return g_updateTest ? "0.0.0" : APP_VERSION_STR; }
bool UpdateAvailable() { return g_update.ok && update::CompareVersions(g_update.version, CurrentVersion()) > 0; }

// ---- efficiency -----------------------------------------------------------------------------------------

// Windows 11 "efficiency mode" / EcoQoS: the scheduler runs this process on efficient cores at low clock.
// Ignored on systems that do not support it.
void EnableEcoQoS()
{
    struct PowerThrottlingState
    {
        ULONG Version, ControlMask, StateMask;
    } st{1, 0x1 /* EXECUTION_SPEED */, 0x1};
    typedef BOOL(WINAPI * SetInfoFn)(HANDLE, int, LPVOID, DWORD);
    auto fn = (SetInfoFn)(void *)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "SetProcessInformation");
    if (fn) fn(GetCurrentProcess(), 4 /* ProcessPowerThrottling */, &st, sizeof st);
}

// ---- tray icon ------------------------------------------------------------------------------------------

// The logo (scripts/make_icon.py): a "P" whose bowl is a ring gauge, filled to the level in the level's
// color. The dark tile keeps it readable on light and dark taskbars. Coordinates are on a 1024 grid.
HICON MakeLogoIcon(int percent, bool charging)
{
    using namespace Gdiplus;
    int s = GetSystemMetrics(SM_CXSMICON);
    Bitmap bmp(s, s, PixelFormat32bppARGB);
    Graphics g(&bmp);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(PixelOffsetModeHalf);
    g.ScaleTransform(s / 1024.0f, s / 1024.0f);

    Color fill = charging ? Color(77, 166, 255) : percent < 0 ? Color(144, 144, 144)
                 : percent <= 20 ? Color(242, 95, 92) : percent <= 40 ? Color(245, 184, 61) : Color(61, 214, 140);
    float w = s <= 24 ? 150.0f : 112.0f; // thicker strokes, or the ring disappears
    float r = 205, x = 344, cx = x + r, cy = 400;

    draw::FillRound(g, RectF(0, 0, 1024, 1024), 230, Color(30, 31, 35));
    RectF ring(cx - r, cy - r, 2 * r, 2 * r);
    Pen track(Color(66, 69, 78), w), gauge(fill, w);
    g.DrawEllipse(&track, ring);
    gauge.SetEndCap(LineCapRound);
    int level = percent < 0 ? 100 : std::min(std::max(percent, 12), 100);
    g.DrawArc(&gauge, ring, 230.0f, 2.6f * level); // clockwise, over the part the stem does not cover
    float top = cy - r - w / 2;
    bool low = !charging && percent >= 0 && percent <= 20; // the whole mark warns: the arc alone is tiny
    draw::FillRound(g, RectF(x - w / 2, top, w, 896 - top), w / 2, low ? fill : Color(244, 246, 248));

    HICON icon = nullptr;
    bmp.GetHICON(&icon);
    return icon;
}

// The other tray style: just the level, in large digits in the level's color.
HICON MakeNumberIcon(int percent, bool charging)
{
    using namespace Gdiplus;
    int s = GetSystemMetrics(SM_CXSMICON);
    Bitmap bmp(s, s, PixelFormat32bppARGB);
    Graphics g(&bmp);
    g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    const bool light = widget::LightTaskbar();
    Color color = charging ? Color(77, 166, 255) : percent <= 20 ? Color(242, 95, 92)
                  : percent <= 40 ? Color(245, 184, 61) : light ? Color(25, 25, 25) : Color(255, 255, 255);
    FontFamily family(L"Segoe UI");
    Font font(&family, s * (percent >= 100 ? 0.62f : 0.88f), FontStyleBold, UnitPixel);
    StringFormat format(StringFormat::GenericTypographic());
    format.SetAlignment(StringAlignmentCenter);
    format.SetLineAlignment(StringAlignmentCenter);
    SolidBrush brush(color);
    const std::wstring text = std::to_wstring(percent);
    g.DrawString(text.c_str(), -1, &font, RectF(-2, 0, s + 4.0f, (REAL)s), &format, &brush);
    HICON icon = nullptr;
    bmp.GetHICON(&icon);
    return icon;
}

void TrayAdd()
{
    NOTIFYICONDATAW nid{sizeof nid};
    nid.hWnd = g_host;
    nid.uID = kTrayId;
    nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP | NIF_SHOWTIP;
    nid.uCallbackMessage = WM_TRAY;
    nid.hIcon = g_trayIcon ? g_trayIcon : MakeLogoIcon(-1, false);
    if (!g_trayIcon) g_trayIcon = nid.hIcon;
    lstrcpynW(nid.szTip, L"Phevy Battery", ARRAYSIZE(nid.szTip));
    Shell_NotifyIconW(NIM_ADD, &nid);
    nid.uVersion = NOTIFYICON_VERSION_4;
    Shell_NotifyIconW(NIM_SETVERSION, &nid);
}

void TrayUpdate(const std::wstring &tip, int percent, bool charging)
{
    HICON icon = g_settings.trayStyle == 1 && percent >= 0 ? MakeNumberIcon(percent, charging) : MakeLogoIcon(percent, charging);
    NOTIFYICONDATAW nid{sizeof nid};
    nid.hWnd = g_host;
    nid.uID = kTrayId;
    nid.uFlags = NIF_ICON | NIF_TIP | NIF_SHOWTIP;
    nid.hIcon = icon;
    lstrcpynW(nid.szTip, tip.c_str(), ARRAYSIZE(nid.szTip));
    Shell_NotifyIconW(NIM_MODIFY, &nid);
    if (g_trayIcon) DestroyIcon(g_trayIcon);
    g_trayIcon = icon;
}

bool g_balloonIsUpdate = false; // the last balloon offers an update (a click starts it)

void Notify(const std::wstring &title, const std::wstring &text, bool isUpdate = false)
{
    if (!g_settings.notify) return;
    g_balloonIsUpdate = isUpdate;
    NOTIFYICONDATAW nid{sizeof nid};
    nid.hWnd = g_host;
    nid.uID = kTrayId;
    nid.uFlags = NIF_INFO;
    nid.dwInfoFlags = NIIF_INFO | NIIF_RESPECT_QUIET_TIME | (g_settings.sound ? 0 : NIIF_NOSOUND);
    lstrcpynW(nid.szInfoTitle, title.c_str(), ARRAYSIZE(nid.szInfoTitle));
    lstrcpynW(nid.szInfo, text.c_str(), ARRAYSIZE(nid.szInfo));
    Shell_NotifyIconW(NIM_MODIFY, &nid);
}

// ---- model ----------------------------------------------------------------------------------------------

std::wstring ShortName(const std::string &name)
{
    std::wstring w = Widen(name);
    return w.size() > 22 ? w.substr(0, 21) + L"…" : w;
}

void CheckAlerts(const panel::Row &r)
{
    const auto &in = r.insight;
    AlertState &a = g_alerts[r.info.key];
    std::wstring name = Widen(r.info.name);
    if (!r.info.connected || in.percent < 0 || settings::Muted(r.info.key)) return;
    if (in.charging)
    {
        a.low = false;
        if (g_settings.alertFull && in.percent >= 100 && !a.full)
        {
            a.full = true;
            Notify(name + tx(L" doldu", L" is fully charged"),
                   tx(L"Pil sağlığı için şarjdan çıkarabilirsin.", L"You can unplug it to keep the battery healthy."));
        }
        if (g_settings.limit80 && in.percent >= 80 && in.percent < 100 && !a.limit)
        {
            a.limit = true;
            Notify(name + L" " + FormatPercent(in.percent),
                   tx(L"Pil koruma: %80 civarında şarjı kesmek pilin ömrünü uzatır.",
                      L"Battery care: unplugging at about 80% makes the battery last longer."));
        }
        return;
    }
    a.full = a.limit = false;
    const int own = settings::DeviceLowPercent(r.info.key);
    bool lowLevel = in.percent <= (own ? own : g_settings.lowPercent);
    // Use the early end of the range: better a reminder a little early than a dead mouse.
    double soonest = in.remainingHoursLo > 0 ? in.remainingHoursLo : in.remainingHours;
    bool lowTime = soonest > 0 && soonest <= g_settings.lowMinutes / 60.0;
    // Once per charge, or again every so often when asked for (not while the device sleeps).
    bool again = a.low && g_settings.repeatMinutes && !r.info.asleep && Now() - a.lowAt >= g_settings.repeatMinutes * 60;
    if (g_settings.alertLow && (lowLevel || lowTime) && (!a.low || again))
    {
        a.low = true;
        a.lowAt = Now();
        std::wstring text = FormatPercent(in.percent);
        if (in.remainingHours > 0)
            text += tx(L" · tahminen ", L" · about ") + FormatHoursRange(in.remainingHoursLo, in.remainingHoursHi) +
                    tx(L" kullanım kaldı", L" of use left");
        Notify(name + tx(L" pili azalıyor", L" battery is low"), text + tx(L". Şarja takmayı unutma.", L". Time to charge it."));
    }
}

std::vector<settings::Device> SettingsDevices();

void UpdateListening(); // for a sleeping mouse, defined with the device checks

void RebuildModel(bool alerts)
{
    int64_t now = g_demo ? g_model.now : Now();
    g_model.now = now;
    g_model.rows.clear();
    for (auto &kv : g_store->Devices())
    {
        const history::Device &d = kv.second;
        if (now - d.lastSeen > 30 * 86400LL && !settings::Pinned(kv.first)) continue; // forgotten devices
        panel::Row r;
        r.info = d.info;
        r.lastSeen = d.lastSeen;
        const std::wstring own = settings::DeviceName(r.info.key);
        if (!own.empty()) r.info.name = Narrow(own);
        r.insight = analytics::Analyze(d.samples, now, LocalOffsetSec());
        if (r.insight.percent < 0) r.insight.percent = d.info.percent;
        for (auto it = d.samples.rbegin(); it != d.samples.rend(); ++it)
        {
            if (it->t < now - 49 * 3600) break;
            r.spark.push_back(*it);
        }
        std::reverse(r.spark.begin(), r.spark.end());
        g_model.rows.push_back(std::move(r));
    }
    std::stable_sort(g_model.rows.begin(), g_model.rows.end(), [](const panel::Row &a, const panel::Row &b) {
        if (a.info.connected != b.info.connected) return a.info.connected;
        if (a.info.connected) return a.info.name < b.info.name;
        return a.lastSeen > b.lastSeen;
    });

    // Header status
    if (g_demo) g_model.status = tx(L"Demo verisi · gerçek cihazlar okunmuyor", L"Demo data · real devices are not read");
    else if (!g_lastError.empty()) g_model.status = g_lastError;
    else if (g_lastPoll)
        g_model.status = tx(L"Güncellendi: ", L"Updated ") + FormatAgo(now - g_lastPoll) +
                         (g_lastKind == source::Kind::HubSnapshot ? tx(L" · BatteryHub açık", L" · BatteryHub is running")
                                                                  : std::wstring());
    else g_model.status = tx(L"İlk okuma yapılıyor…", L"Reading devices…");
    if (UpdateAvailable())
        g_model.status = tx(L"Güncelleme var: ", L"Update available: ") + Widen(g_update.version) + L" · " + g_model.status;

    // Tray: the lowest connected device, and a tooltip with every connected one.
    int lowest = -1;
    bool lowestCharging = false;
    std::wstring tip = L"Phevy Battery";
    std::vector<taskbar::Item> bar;
    g_widgetKeys.clear();
    for (const auto &r : g_model.rows)
    {
        const bool live = r.info.connected && r.insight.percent >= 0;
        // Connected devices sort first, so pinned ones only take the places left over.
        if (bar.size() < 4 && !settings::HiddenOnTaskbar(r.info.key) && // tidy taskbar; the panel lists all
            (live || (!r.info.connected && settings::Pinned(r.info.key))))
        {
            widget::Item item;
            item.kind = r.info.kind;
            item.conn = widget::ConnFromVia(r.info.via);
            item.off = !live;
            if (live)
            {
                item.percent = r.insight.percent;
                item.charging = r.insight.charging;
                item.asleep = r.info.asleep;
            }
            bar.push_back(item);
            g_widgetKeys.push_back(r.info.key);
        }
        if (!live) continue;
        if (lowest < 0 || r.insight.percent < lowest)
        {
            lowest = r.insight.percent;
            lowestCharging = r.insight.charging;
        }
        std::wstring line = L"\n" + ShortName(r.info.name) + L": " + FormatPercent(r.insight.percent);
        if (r.insight.charging) line += L" ⚡";
        else if (r.insight.remainingHours > 0)
            line += L" (" + FormatHoursRange(r.insight.remainingHoursLo, r.insight.remainingHoursHi) + L")";
        if (tip.size() + line.size() < 127) tip += line;
        if (alerts) CheckAlerts(r);
    }
    TrayUpdate(tip, lowest, lowestCharging);
    taskbar::SetItems(bar);
    settings::UpdateDevices(SettingsDevices(), now);
    for (const auto &r : g_model.rows)
        if (r.info.key == hovercard::Key()) hovercard::Update(r, now);
    panel::Refresh(g_panel);
    UpdateListening();
}

// Devices for the settings window: those the panel would list.
std::vector<settings::Device> SettingsDevices()
{
    std::vector<settings::Device> out;
    for (const auto &r : g_model.rows)
        // the device's own name: the window shows the chosen one over it
        out.push_back({r.info.key, g_store->Devices()[r.info.key].info.name, r.info.kind, r.info.via, r.info.connected,
                       r.lastSeen, r.insight.percent, r.insight.charging});
    return out;
}

void ApplySettings()
{
    g_settings = settings::Load();
    SetLanguage(g_settings.language == 1   ? Lang::Tr
                : g_settings.language == 2 ? Lang::En
                                           : SystemLanguage());
    SetPercentSignFirst(g_settings.percentFirst);
    draw::SetThemeMode(g_settings.theme);
}

// ---- polling --------------------------------------------------------------------------------------------

// WM_POLL_DONE wParam flags.
constexpr WPARAM kPollComplete = 1; // lists every device (disconnections may be recorded)
constexpr WPARAM kPollFinal = 2;    // the last result of this poll

// Our own Bluetooth readings replace the engine's / snapshot's for the same device.
void MergeBluetooth(std::vector<DeviceReading> &into, const std::vector<DeviceReading> &bt)
{
    for (const DeviceReading &b : bt)
    {
        bool replaced = false;
        for (DeviceReading &d : into)
            if (d.key == b.key)
            {
                d = b;
                replaced = true;
            }
        if (!replaced) into.push_back(b);
    }
}

DWORD WINAPI PollThread(LPVOID engine)
{
    // 1. Our Bluetooth reader (milliseconds), plus BatteryHub's snapshot when it runs: shown right away.
    std::vector<DeviceReading> bt = bluetooth::Read();
    auto *quick = new source::Result(engine ? source::Result() : source::ReadSnapshot());
    MergeBluetooth(quick->devices, bt);
    for (const DeviceReading &d : bt) quick->btKeys.push_back(d.key);
    if (!bt.empty()) quick->ok = true;
    if (quick->kind == source::Kind::None) quick->kind = source::Kind::Bluetooth;
    WPARAM quickFlags = engine ? 0 : kPollFinal;
    if (!PostMessageW(g_host, WM_POLL_DONE, quickFlags, (LPARAM)quick)) delete quick;
    if (!engine) return 0;

    // 2. The engine for everything else (dongles...), seconds later.
    auto *full = new source::Result(source::RunEngine(ExeDir() + L"\\engine\\BatteryHub.exe", kEngineTimeoutMs));
    if (LogEnabled())
    {
        std::string keys;
        for (const DeviceReading &d : full->devices)
            keys += " " + d.key + (d.connected ? "" : "(off)") + (d.asleep ? "(asleep)" : "");
        Log("engine: ok=%d error='%s' devices:%s", (int)full->ok, Narrow(full->error).c_str(), keys.c_str());
    }
    if (full->ok) MergeBluetooth(full->devices, bt);
    if (!PostMessageW(g_host, WM_POLL_DONE, kPollComplete | kPollFinal, (LPARAM)full)) delete full;
    return 0;
}

// The engine's keys for receiver devices end in the receiver's USB product id ("xenta:FA60"). A device is
// only judged by it after that receiver has been seen plugged in, so other key forms are left alone.
void CheckReceivers(int64_t now)
{
    ULONG len = 0;
    const ULONG flags = CM_GETIDLIST_FILTER_ENUMERATOR | CM_GETIDLIST_FILTER_PRESENT;
    if (CM_Get_Device_ID_List_SizeW(&len, L"USB", flags) != CR_SUCCESS || len < 2) return;
    std::wstring ids(len, L'\0');
    if (CM_Get_Device_ID_ListW(L"USB", &ids[0], len, flags) != CR_SUCCESS) return;
    CharUpperBuffW(&ids[0], len);
    for (auto &kv : g_store->Devices())
    {
        const std::string &key = kv.first;
        const size_t colon = key.rfind(':');
        if (key.rfind("bt:", 0) == 0 || colon == std::string::npos || key.size() - colon != 5) continue;
        std::wstring pid = L"&PID_" + Widen(key.substr(colon + 1));
        CharUpperBuffW(&pid[0], (DWORD)pid.size());
        if (ids.find(pid) != std::wstring::npos)
        {
            g_usbSeen.insert(key);
            if (g_unplugged.erase(key)) g_store->Reconnect(key, now);
        }
        else if (g_usbSeen.count(key))
        {
            g_unplugged.insert(key);
            g_store->Disconnect(key, now);
        }
    }
}

// A sleeping receiver mouse sends Windows no event when it wakes, only input. While one is shown asleep
// (and only then) the app listens for mouse input; the first from that receiver wakes it on screen.
bool g_listening = false, g_listenPaused = false;

std::vector<std::string> SleepingMice()
{
    std::vector<std::string> keys;
    for (const auto &kv : g_store->Devices())
    {
        const history::Device &d = kv.second;
        if (d.info.kind == "mouse" && (d.info.asleep || !d.info.connected) && g_usbSeen.count(kv.first) &&
            !g_unplugged.count(kv.first))
            keys.push_back(kv.first);
    }
    return keys;
}

void Listen(bool on)
{
    if (on == g_listening) return;
    RAWINPUTDEVICE mouse{1, 2, on ? (DWORD)RIDEV_INPUTSINK : (DWORD)RIDEV_REMOVE, on ? g_host : nullptr};
    if (!RegisterRawInputDevices(&mouse, 1, sizeof mouse)) return;
    g_listening = on;
    Log("wake: listening %d", (int)on);
}

void UpdateListening() { Listen(!g_listenPaused && !SleepingMice().empty()); }

void OnMouseInput(HRAWINPUT input)
{
    if (!g_listening) return; // input already queued when listening stopped
    RAWINPUTHEADER header{};
    UINT size = sizeof header;
    wchar_t name[256] = L"";
    UINT chars = 256;
    if (GetRawInputData(input, RID_HEADER, &header, &size, sizeof header) == (UINT)-1) return;
    if (header.hDevice && (int)GetRawInputDeviceInfoW(header.hDevice, RIDI_DEVICENAME, name, &chars) > 0)
    {
        CharUpperBuffW(name, (DWORD)wcslen(name));
        for (const std::string &key : SleepingMice())
        {
            std::wstring pid = L"PID_" + Widen(key.substr(key.rfind(':') + 1));
            CharUpperBuffW(&pid[0], (DWORD)pid.size());
            if (!wcsstr(name, pid.c_str())) continue;
            Log("wake: input from %s", key.c_str());
            g_store->Reconnect(key, Now());
            RebuildModel(true); // stops listening when none is left asleep
            SetTimer(g_host, kTimerDevice, kDeviceSettleMs, nullptr); // and read its level
            return;
        }
    }
    // Another mouse or the touchpad: do not be woken by every movement, look again shortly.
    g_listenPaused = true;
    Listen(false);
    SetTimer(g_host, kTimerListen, kListenPauseMs, nullptr);
}

// Right after a device change, without waiting for the engine: a headset switched off, Bluetooth turned
// off, or a receiver pulled out or plugged back in shows on the taskbar at once.
void CheckDevices()
{
    const std::vector<DeviceReading> bt = bluetooth::Read();
    const int64_t now = Now();
    std::set<std::string> listed;
    for (const DeviceReading &d : bt)
    {
        listed.insert(d.key);
        g_btSeen.insert(d.key);
    }
    for (const std::string &key : g_btSeen)
        if (!listed.count(key)) g_store->Disconnect(key, now);
    g_store->Record(bt, now, false);
    CheckReceivers(now);
    RebuildModel(true);
}

// engine = true: full read by the engine (every device); false: BatteryHub's snapshot if it is running.
void StartPoll(bool engine)
{
    if (g_demo || g_polling) return;
    Log("poll: start %s", engine ? "engine" : "snapshot");
    g_polling = true;
    if (engine)
    {
        g_engineStarted = Now();
        g_model.busy = true;
        panel::Refresh(g_panel);
    }
    HANDLE th = CreateThread(nullptr, 64 * 1024, PollThread, engine ? (LPVOID)1 : nullptr,
                             STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr);
    if (th) CloseHandle(th);
    else g_polling = g_model.busy = false;
}

void OnPollDone(WPARAM flags, source::Result *r)
{
    bool complete = flags & kPollComplete;
    if (flags & kPollFinal)
    {
        g_polling = false;
        g_model.busy = false;
    }
    int64_t now = Now();
    Log("poll: result %s ok=%d devices=%d", complete ? "complete" : "quick", (int)r->ok, (int)r->devices.size());
    g_btSeen.insert(r->btKeys.begin(), r->btKeys.end());
    if (r->ok)
    {
        // A doubtful reading (awake device suddenly asleep or gone) is checked again in 30 seconds.
        if (g_store->Record(r->devices, now, complete)) SetTimer(g_host, kTimerDevice, 30 * 1000, nullptr);
        g_lastPoll = now;
        g_lastKind = r->kind;
        if (complete)
        {
            g_lastEngine = now;
            g_lastError.clear();
        }
    }
    else if (complete || (flags & kPollFinal && !r->error.empty())) g_lastError = r->error;
    delete r;
    CheckReceivers(now); // a read that started before a receiver was pulled must not bring it back
    RebuildModel(true);
}

// ---- updates --------------------------------------------------------------------------------------------

struct Download
{
    std::wstring path, error;
};

DWORD WINAPI CheckThread(LPVOID manual)
{
    auto *r = new update::Release(update::CheckLatest());
    if (!PostMessageW(g_host, WM_UPDATE_CHECKED, manual ? 1 : 0, (LPARAM)r)) delete r;
    return 0;
}

DWORD WINAPI DownloadThread(LPVOID release)
{
    auto *rel = (update::Release *)release;
    auto *d = new Download;
    d->path = update::DownloadInstaller(*rel, d->error);
    delete rel;
    if (!PostMessageW(g_host, WM_UPDATE_DOWNLOADED, 0, (LPARAM)d)) delete d;
    return 0;
}

int64_t RegQword(const wchar_t *name)
{
    ULONGLONG v = 0;
    DWORD size = sizeof v;
    RegGetValueW(HKEY_CURRENT_USER, L"Software\\PhevyBattery", name, RRF_RT_REG_QWORD, nullptr, &v, &size);
    return (int64_t)v;
}

void SetRegQword(const wchar_t *name, int64_t v)
{
    ULONGLONG q = (ULONGLONG)v;
    RegSetKeyValueW(HKEY_CURRENT_USER, L"Software\\PhevyBattery", name, REG_QWORD, &q, sizeof q);
}

void CheckForUpdate(bool manual)
{
    if (g_demo || g_updateBusy) return;
    g_updateBusy = true;
    if (!manual) SetRegQword(L"LastUpdateCheck", Now());
    HANDLE th = CreateThread(nullptr, 64 * 1024, CheckThread, manual ? (LPVOID)1 : nullptr,
                             STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr);
    if (th) CloseHandle(th);
    else g_updateBusy = false;
}

void OnUpdateChecked(bool manual, update::Release *r)
{
    g_updateBusy = false;
    if (r->ok) g_update = *r;
    Log("update: latest %s (this %s), installer %s, sha256 %s", r->version.c_str(), CurrentVersion().c_str(),
        r->assetName.c_str(), r->sha256.empty() ? "missing" : "present");
    if (UpdateAvailable())
    {
        // Tell once per version, unless the user asked.
        wchar_t told[64] = L"";
        DWORD size = sizeof told;
        RegGetValueW(HKEY_CURRENT_USER, L"Software\\PhevyBattery", L"NotifiedVersion", RRF_RT_REG_SZ, nullptr, told, &size);
        std::wstring v = Widen(g_update.version);
        if (manual || v != told)
        {
            RegSetKeyValueW(HKEY_CURRENT_USER, L"Software\\PhevyBattery", L"NotifiedVersion", REG_SZ, v.c_str(),
                            (DWORD)((v.size() + 1) * sizeof(wchar_t)));
            Notify(tx(L"Phevy Battery ", L"Phevy Battery ") + v + tx(L" hazır", L" is available"),
                   tx(L"Güncellemek için buraya tıkla.", L"Click here to update."), true);
        }
    }
    else if (manual)
    {
        if (r->ok)
            Notify(tx(L"Phevy Battery güncel", L"Phevy Battery is up to date"),
                   tx(L"Kullandığın sürüm: ", L"You have version ") + Widen(CurrentVersion()));
        else Notify(tx(L"Güncellemeler denetlenemedi", L"Could not check for updates"), r->error);
    }
    delete r;
    RebuildModel(false);
}

void StartUpdate()
{
    if (!UpdateAvailable() || g_updateBusy) return;
    // A copy the installer did not put in place (zip, build folder) cannot update itself: show the release.
    if (!update::IsInstalledCopy() && !g_updateTest)
    {
        ShellExecuteW(nullptr, L"open", Widen(g_update.pageUrl).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        return;
    }
    g_updateBusy = true;
    Notify(tx(L"Güncelleme indiriliyor", L"Downloading the update"), Widen(g_update.assetName));
    auto *job = new update::Release(g_update);
    if (g_updateBadHash) job->sha256 = std::string(64, '0');
    HANDLE th = CreateThread(nullptr, 64 * 1024, DownloadThread, job,
                             STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr);
    if (th) CloseHandle(th);
    else g_updateBusy = false;
}

void OnUpdateDownloaded(Download *d)
{
    g_updateBusy = false;
    if (d->path.empty())
    {
        Log("update: refused: %s", Narrow(d->error).c_str());
        Notify(tx(L"Güncelleme yapılamadı", L"Update failed"), d->error);
    }
    else if (g_updateTest)
        Log("update: verified %s; --update-test: not running the installer", Narrow(d->path).c_str());
    else if (!update::RunInstaller(d->path, settings::Load().autostart, Language() == Lang::En))
        Notify(tx(L"Güncelleme yapılamadı", L"Update failed"), tx(L"Kurulum başlatılamadı", L"Could not start the installer"));
    // On success the installer closes this app (cleanly) and starts the new version.
    delete d;
}

// Every minute: the engine when its last run is old enough, otherwise the cheap snapshot; once a day, a
// look for updates.
void OnTick()
{
    // A pinned receiver device that is off or asleep sends no Windows event when it wakes: look every
    // minute until it does. A receiver device that is charging or low changes what the user does next, so it
    // is read every minute too.
    int64_t every = g_settings.pollMinutes * 60;
    for (const auto &r : g_model.rows)
    {
        if (widget::ConnFromVia(r.info.via) == widget::Conn::Bluetooth) continue; // read from Windows
        const int percent = r.insight.percent;
        if (!r.info.connected || r.info.asleep)
        {
            if (settings::Pinned(r.info.key)) every = 60;
            continue;
        }
        const int own = settings::DeviceLowPercent(r.info.key);
        if (percent >= 0 && percent < 100 &&
            (r.insight.charging || percent <= (own ? own : g_settings.lowPercent)))
            every = 60;
    }
    // Counted from the start of the last run: a run takes ~10 s, which would otherwise cost a whole tick.
    // After a failed run, count from the last good one so it is tried again at the next tick.
    const int64_t since = g_lastError.empty() ? g_engineStarted : g_lastEngine;
    StartPoll(Now() - since >= every - 5);
    if (g_settings.autoUpdate && Now() - RegQword(L"LastUpdateCheck") >= 86400) CheckForUpdate(false);
}

// ---- demo -----------------------------------------------------------------------------------------------

void LoadDemo()
{
    sim::Config mouse;
    mouse.days = 75;
    mouse.hoursPerCharge = 46;
    mouse.hoursPerChargeEnd = 40;
    mouse.onHoursPerDay = 9;
    mouse.onFromHour = 6;
    mouse.chargeAt = 12;
    sim::Output m = sim::Run(mouse);
    int64_t now = m.end - 13 * 3600 + 1800; // late afternoon of the last day
    while (!m.samples.empty() && m.samples.back().t > now) m.samples.pop_back();
    // make sure the mouse is discharging at a mid level at "now"
    g_model.now = now;
    DeviceReading mi{"demo:mouse", "Phevy Demo Mouse", "mouse", "2.4 GHz receiver"};
    mi.percent = m.samples.empty() ? -1 : m.samples.back().percent;
    g_store->Inject(mi, m.samples);

    sim::Config head;
    head.start = mouse.start;
    head.days = 75;
    head.hoursPerCharge = 30;
    head.hoursPerChargeEnd = 30;
    head.onHoursPerDay = 9;
    head.onFromHour = 6;
    head.step = 10;
    head.chargeAt = 22;
    head.chargePerHour = 45;
    sim::Output h = sim::Run(head);
    std::vector<Sample> hs;
    for (const Sample &s : h.samples)
        if (s.t <= now) hs.push_back(s);
    // Plugged in 40 minutes ago at 30%.
    int64_t plug = now - 40 * 60;
    while (!hs.empty() && hs.back().t >= plug) hs.pop_back();
    int lvl = 30;
    for (int64_t t = plug; t <= now; t += 300)
    {
        Sample s{t, std::min(100, lvl + (int)((t - plug) / 3600.0 * 45) / 10 * 10), true, true, false};
        if (hs.empty() || history::ShouldAppend(hs.back(), s)) hs.push_back(s);
    }
    DeviceReading hi{"demo:headset", Narrow(tx(L"Demo Kulaklık", L"Demo Headset")), "headset", "Bluetooth"};
    hi.percent = hs.back().percent;
    hi.charging = true;
    g_store->Inject(hi, hs);

    // Devices that are discharging at a given level right now: simulate a history, cut it the first time
    // the level reaches `target` during the last week, and move it so that moment is "now".
    auto discharging = [&](sim::Config c, int target, const DeviceReading &info) {
        c.start = mouse.start;
        sim::Output o = sim::Run(c);
        size_t cut = 0;
        for (size_t i = 0; i < o.samples.size(); ++i)
            if (!o.samples[i].charging && o.samples[i].percent <= target && o.samples[i].t >= o.end - 7 * 86400)
            {
                cut = i;
                break;
            }
        std::vector<Sample> s(o.samples.begin(), o.samples.begin() + cut + 1);
        int64_t shift = (now - 120) - s.back().t;
        for (Sample &x : s) x.t += shift;
        DeviceReading d = info;
        d.percent = s.back().percent;
        g_store->Inject(d, s);
    };

    // Low battery (red): a keyboard at ~12%.
    sim::Config kb;
    kb.days = 60;
    kb.hoursPerCharge = 60;
    kb.hoursPerChargeEnd = 52;
    kb.onHoursPerDay = 9;
    kb.onFromHour = 6;
    kb.chargeAt = 6;
    discharging(kb, 12, {"demo:keyboard", Narrow(tx(L"Demo Klavye", L"Demo Keyboard")), "keyboard", "Bluetooth"});

    // Getting low (amber): earbuds at ~34%.
    sim::Config eb;
    eb.days = 40;
    eb.hoursPerCharge = 7;
    eb.hoursPerChargeEnd = 6;
    eb.onHoursPerDay = 4;
    eb.onFromHour = 8;
    eb.chargeAt = 10;
    eb.chargePerHour = 80;
    discharging(eb, 34, {"demo:earbuds", Narrow(tx(L"Demo Kulak İçi", L"Demo Earbuds")), "headset", "Bluetooth"});

    // Not connected: a controller seen 5 hours ago.
    std::vector<Sample> gs;
    for (int i = 0; i < 40; ++i) gs.push_back({now - 30 * 3600 + i * 600, 84 - i / 8, false, true, false});
    gs.push_back({now - 5 * 3600, 80, false, false, false});
    DeviceReading gi{"demo:gamepad", Narrow(tx(L"Demo Oyun Kolu", L"Demo Controller")), "controller", "Bluetooth"};
    gi.percent = 80;
    gi.connected = false;
    g_store->Inject(gi, gs);
    g_store->Devices()["demo:gamepad"].lastSeen = now - 5 * 3600;
    g_store->Devices()["demo:gamepad"].info.connected = false;
}

// ---- window ---------------------------------------------------------------------------------------------

RECT TrayIconRect()
{
    NOTIFYICONIDENTIFIER id{sizeof id};
    id.hWnd = g_host;
    id.uID = kTrayId;
    RECT r{};
    if (FAILED(Shell_NotifyIconGetRect(&id, &r))) SetRectEmpty(&r);
    return r;
}

void TogglePanel(const RECT &anchor)
{
    hovercard::Hide();
    if (panel::Visible(g_panel)) panel::Hide(g_panel);
    else if (GetTickCount64() - panel::LastAutoHideTick() > 300) // the click that just closed it
    {
        RebuildModel(false); // fresh "x min ago"
        panel::Show(g_panel, anchor);
    }
}

std::wstring ReportPath() { return DataDir() + L"\\device-report.txt"; }

bool WriteReport()
{
    std::vector<DeviceReading> devices;
    for (const auto &kv : g_store->Devices()) devices.push_back(kv.second.info);
    return report::Write(ReportPath(), devices, CurrentVersion());
}

// Writes the report, shows it in Notepad and offers the page where it can be attached to an issue.
void ReportMissingDevice()
{
    if (!WriteReport())
    {
        Notify(tx(L"Rapor yazılamadı", L"Could not write the report"), ReportPath());
        return;
    }
    ShellExecuteW(nullptr, L"open", L"notepad.exe", (L"\"" + ReportPath() + L"\"").c_str(), nullptr, SW_SHOWNORMAL);
    std::wstring text = tx(L"Cihaz raporu hazır ve Not Defteri'nde açıldı. Hiçbir yere gönderilmedi.\n\n"
                           L"Bildirmek için dosyayı kontrol edip GitHub'da yeni bir kayda ekleyin. Sayfa açılsın mı?",
                           L"The device report is ready and open in Notepad. It has not been sent anywhere.\n\n"
                           L"To report it, check the file and attach it to a new GitHub issue. Open that page?");
    if (MessageBoxW(nullptr, text.c_str(), L"Phevy Battery", MB_YESNO | MB_ICONINFORMATION | MB_SETFOREGROUND) == IDYES)
        ShellExecuteW(nullptr, L"open", L"https://github.com/phevyy/phevy_battery/issues/new", nullptr, nullptr,
                      SW_SHOWNORMAL);
}

// The tray's and the widget's menu (menu.cpp), with the connected devices on top.
void ShowMenu()
{
    hovercard::Hide();
    panel::Hide(g_panel);
    std::vector<menu::Device> devices;
    for (const auto &r : g_model.rows)
        if (r.info.connected && r.insight.percent >= 0 && devices.size() < 4)
            devices.push_back({r.info.kind, Widen(r.info.name), r.insight.percent, r.insight.charging});

    std::vector<menu::Item> items;
    if (UpdateAvailable())
        items.push_back({kCmdUpdate, L"\uE896", tx(L"Güncelle: sürüm ", L"Update to version ") + Widen(g_update.version),
                         false, menu::Style::Accent});
    items.push_back({kCmdShow, L"\uE8A9", tx(L"Paneli aç", L"Open panel")});
    items.push_back({panel::kCmdRefresh, L"\uE72C", tx(L"Şimdi yenile", L"Refresh now")});
    items.push_back({kCmdSettings, L"\uE713", tx(L"Ayarlar", L"Settings"), true});
    items.push_back({kCmdReport, L"\uE9CE", tx(L"Cihazım görünmüyor", L"My device is missing")});
    items.push_back({kCmdOpenData, L"\uE838", tx(L"Veri klasörünü aç", L"Open data folder"), true});
    items.push_back({kCmdCheckUpdate, L"\uE895", tx(L"Güncellemeleri denetle", L"Check for updates")});
    items.push_back({kCmdAbout, L"\uE946", tx(L"Hakkında ve lisanslar", L"About and licenses")});
    items.push_back({kCmdExit, L"\uE7E8", tx(L"Çıkış", L"Exit"), true, menu::Style::Danger});
    SetForegroundWindow(g_host);
    menu::Show(g_inst, g_host, Widen(CurrentVersion()), std::move(devices), std::move(items));
}

void OnCommand(UINT id)
{
    switch (id)
    {
    case kCmdShow:
        if (!panel::Visible(g_panel))
        {
            RebuildModel(false);
            panel::Show(g_panel, TrayIconRect());
        }
        break;
    case panel::kCmdRefresh: StartPoll(true); break;
    case kCmdSettings:
    case panel::kCmdSettings:
        panel::Hide(g_panel);
        settings::Show(SettingsDevices(), g_demo ? g_model.now : Now());
        break;
    case kCmdOpenData: ShellExecuteW(nullptr, L"open", g_store->Dir().c_str(), nullptr, nullptr, SW_SHOWNORMAL); break;
    case kCmdReport: ReportMissingDevice(); break;
    case kCmdAbout:
    {
        std::wstring notice = ExeDir() + L"\\NOTICE.txt";
        ShellExecuteW(nullptr, L"open", notice.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        break;
    }
    case kCmdUpdate: StartUpdate(); break;
    case kCmdCheckUpdate: CheckForUpdate(true); break;
    case kCmdExit: DestroyWindow(g_host); break;
    }
}

LRESULT CALLBACK HostProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == g_taskbarCreated && g_taskbarCreated)
    {
        TrayAdd(); // Explorer restarted
        taskbar::OnTaskbarCreated();
        RebuildModel(false);
        return 0;
    }
    switch (msg)
    {
    case WM_TRAY:
        switch (LOWORD(lp))
        {
        case NIN_SELECT:
        case NIN_KEYSELECT: TogglePanel(TrayIconRect()); break;
        case NIN_BALLOONUSERCLICK:
            if (g_balloonIsUpdate) StartUpdate();
            break;
        case WM_CONTEXTMENU: ShowMenu(); break;
        }
        return 0;
    case WM_SHOW_PANEL: OnCommand(kCmdShow); return 0;
    case WM_UPDATE_CHECKED: OnUpdateChecked(wp != 0, (update::Release *)lp); return 0;
    case WM_UPDATE_DOWNLOADED: OnUpdateDownloaded((Download *)lp); return 0;
    case WM_SETTINGS_CHANGED:
        switch (wp) // what the settings window asks for
        {
        case settings::kTestNotification:
            Notify(tx(L"Deneme bildirimi", L"Test notification"),
                   tx(L"Bildirimler böyle görünecek.", L"This is how notifications look."));
            return 0;
        case settings::kCheckUpdates: CheckForUpdate(true); return 0;
        case settings::kReportDevice: ReportMissingDevice(); return 0;
        case settings::kOpenData: OnCommand(kCmdOpenData); return 0;
        case settings::kOpenLicenses: OnCommand(kCmdAbout); return 0;
        }
        ApplySettings();
        taskbar::SetLook((widget::Style)g_settings.widgetStyle, g_settings.connBadge);
        taskbar::SetAllMonitors(g_settings.allMonitors);
        taskbar::SetEnabled(g_settings.taskbar); // also repaints it (percent style, hidden devices)
        RebuildModel(false);
        return 0;
    case WM_WIDGET_HOVER:
    {
        int idx = (int)(INT_PTR)wp;
        Log("main: widget hover idx=%d keys=%d panel=%d", idx, (int)g_widgetKeys.size(), (int)panel::Visible(g_panel));
        if (idx < 0 || idx >= (int)g_widgetKeys.size() || panel::Visible(g_panel))
        {
            hovercard::Hide();
            return 0;
        }
        if (!g_demo) g_model.now = Now();
        for (const auto &r : g_model.rows)
            if (r.info.key == g_widgetKeys[idx]) hovercard::Show(r, g_model.now, taskbar::ItemScreenRect(idx));
        return 0;
    }
    case WM_WIDGET_CLICK:
        Log("main: widget click %d", (int)wp);
        hovercard::Hide();
        if (wp == 0) TogglePanel(taskbar::ScreenRect());
        else ShowMenu();
        return 0;
    case WM_POLL_DONE: OnPollDone(wp, (source::Result *)lp); return 0;
    case WM_COMMAND: OnCommand(LOWORD(wp)); return 0;
    case WM_TIMER:
        if (wp == kTimerPoll) OnTick();
        else
        {
            KillTimer(hwnd, wp);
            if (wp == kTimerSoon) g_startupDelay = false;
            if (wp == kTimerListen) g_listenPaused = false, UpdateListening();
            else if (wp == kTimerFast) CheckDevices();
            else if (g_polling && wp == kTimerDevice) SetTimer(hwnd, kTimerDevice, kDeviceSettleMs, nullptr); // try again
            else StartPoll(true);
        }
        return 0;
    case WM_INPUT:
        OnMouseInput((HRAWINPUT)lp);
        break; // DefWindowProc frees the input
    case WM_DEVICECHANGE:
        // A Bluetooth headset connecting, a dongle plugged in...: read again once things settle, instead of
        // waiting for the next 5-minute run. Every new event restarts the wait, so a burst is one read.
        if (wp == DBT_DEVICEARRIVAL || wp == DBT_DEVICEREMOVECOMPLETE || wp == DBT_DEVNODES_CHANGED)
        {
            Log("device change 0x%04x", (unsigned)wp);
            if (!g_demo && !g_startupDelay)
            {
                SetTimer(hwnd, kTimerFast, kFastCheckMs, nullptr);
                const int64_t wait = std::clamp<int64_t>(g_lastEngine + kDeviceGapSec - Now(), 0, kDeviceGapSec);
                SetTimer(hwnd, kTimerDevice, std::max(kDeviceSettleMs, (UINT)wait * 1000), nullptr);
            }
        }
        return TRUE;
    case WM_POWERBROADCAST:
        if (wp == PBT_APMSUSPEND)
        {
            // Close the active period before sleeping; stop the timer so nothing runs on wake-up bursts.
            if (!g_demo) g_store->MarkAll(Now());
            KillTimer(hwnd, kTimerPoll);
            KillTimer(hwnd, kTimerDevice);
        }
        else if (wp == PBT_APMRESUMEAUTOMATIC || wp == PBT_APMRESUMESUSPEND)
        {
            SetTimer(hwnd, kTimerPoll, kTickMs, nullptr);
            SetTimer(hwnd, kTimerSoon, 30 * 1000, nullptr); // devices reconnect a few seconds after wake-up
        }
        return TRUE;
    case WM_QUERYENDSESSION: return TRUE;
    case WM_ENDSESSION:
        if (wp && !g_demo) g_store->MarkAll(Now());
        return 0;
    case WM_DISPLAYCHANGE: // a monitor came or went: its taskbar with it
        taskbar::SetEnabled(g_settings.taskbar);
        return 0;
    case WM_SETTINGCHANGE:
        if (lp && lstrcmpW((LPCWSTR)lp, L"ImmersiveColorSet") == 0) // theme: redraw icon and widget
        {
            RebuildModel(false);
            taskbar::SetEnabled(g_settings.taskbar);
        }
        return 0;
    case WM_DESTROY:
    {
        if (!g_demo) g_store->MarkAll(Now());
        taskbar::Shutdown(); // give the taskbar its space back
        if (g_devNotify) UnregisterDeviceNotification(g_devNotify);
        NOTIFYICONDATAW nid{sizeof nid};
        nid.hWnd = hwnd;
        nid.uID = kTrayId;
        Shell_NotifyIconW(NIM_DELETE, &nid);
        PostQuitMessage(0);
        return 0;
    }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// Last resort if the app ever crashes: give the taskbar its space back before Windows ends the process.
LONG WINAPI OnCrash(EXCEPTION_POINTERS *)
{
    taskbar::Shutdown();
    return EXCEPTION_CONTINUE_SEARCH;
}

bool HasArg(int argc, wchar_t **argv, const wchar_t *a)
{
    for (int i = 1; i < argc; ++i)
        if (lstrcmpiW(argv[i], a) == 0) return true;
    return false;
}

} // namespace

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int)
{
    int argc = 0;
    wchar_t **argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    g_demo = HasArg(argc, argv, L"--demo");
    g_updateTest = HasArg(argc, argv, L"--update-test");
    g_updateBadHash = HasArg(argc, argv, L"--update-test-badhash");
    if (g_updateBadHash) g_updateTest = true;
    bool showNow = HasArg(argc, argv, L"--show");
    bool atStartup = HasArg(argc, argv, L"--startup");
    if (HasArg(argc, argv, L"--log")) LogOpen((DataDir() + L"\\debug.log").c_str());
    Log("start demo=%d", (int)g_demo);

    if (HasArg(argc, argv, L"--report")) // write the device report and exit
    {
        g_store = std::make_unique<history::Store>(DataDir() + L"\\history");
        g_store->Load(Now());
        return WriteReport() ? 0 : 1;
    }

    HANDLE mutex = CreateMutexW(nullptr, TRUE, g_demo ? L"Local\\PhevyBattery.Demo" : L"Local\\PhevyBattery");
    if (GetLastError() == ERROR_ALREADY_EXISTS)
    {
        if (HWND other = FindWindowW(kHostClass, g_demo ? L"demo" : L"live")) PostMessageW(other, WM_SHOW_PANEL, 0, 0);
        return 0;
    }

    g_inst = inst;
    SetUnhandledExceptionFilter(OnCrash);
    EnableEcoQoS();
    if (!panel::Init(inst)) return 1;
    ApplySettings();

    WNDCLASSEXW wc{sizeof wc};
    wc.lpfnWndProc = HostProc;
    wc.hInstance = inst;
    wc.lpszClassName = kHostClass;
    RegisterClassExW(&wc);
    // A hidden top-level window (not message-only): it must receive power and session broadcasts.
    g_host = CreateWindowExW(WS_EX_TOOLWINDOW, kHostClass, g_demo ? L"demo" : L"live", WS_POPUP, 0, 0, 0, 0, nullptr,
                             nullptr, inst, nullptr);
    g_taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    ChangeWindowMessageFilterEx(g_host, g_taskbarCreated, MSGFLT_ALLOW, nullptr);

    g_store = std::make_unique<history::Store>(DataDir() + L"\\history");
    g_panel = panel::Create(g_host, &g_model);
    TrayAdd();
    hovercard::Init(inst);
    settings::Init(inst, g_host, WM_SETTINGS_CHANGED);
    taskbar::Init(inst, g_host, WM_WIDGET_CLICK, WM_WIDGET_HOVER);
    taskbar::SetLook((widget::Style)g_settings.widgetStyle, g_settings.connBadge);
    taskbar::SetAllMonitors(g_settings.allMonitors);
    taskbar::SetEnabled(g_settings.taskbar);

    if (g_demo) LoadDemo();
    else g_store->Load(Now());
    RebuildModel(false);

    if (!g_demo)
    {
        SetTimer(g_host, kTimerPoll, kTickMs, nullptr);
        // At sign-in, let Windows settle first; otherwise read right away.
        if (atStartup)
        {
            g_startupDelay = true;
            SetTimer(g_host, kTimerSoon, 60 * 1000, nullptr);
        }
        else StartPoll(true);
        // Device arrivals and removals of every kind (Bluetooth audio, HID, USB dongles).
        DEV_BROADCAST_DEVICEINTERFACE_W filter{};
        filter.dbcc_size = sizeof filter;
        filter.dbcc_devicetype = DBT_DEVTYP_DEVICEINTERFACE;
        g_devNotify = RegisterDeviceNotificationW(g_host, &filter,
                                                  DEVICE_NOTIFY_WINDOW_HANDLE | DEVICE_NOTIFY_ALL_INTERFACE_CLASSES);
    }
    if (showNow) PostMessageW(g_host, WM_SHOW_PANEL, 0, 0);
    // Startup allocations are not needed any more.
    SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0)
    {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    panel::Shutdown();
    if (g_trayIcon) DestroyIcon(g_trayIcon);
    LocalFree(argv);
    CloseHandle(mutex);
    return 0;
}
