#pragma once
// Settings: stored under HKCU\Software\PhevyBattery, edited in a window drawn like the panel.
// Every change is applied at once (no Save button): the window posts `changedMsg` to its owner.
// Pages on the left; Tab / arrows move between controls, Space or Enter use them, Ctrl+Tab changes page.
#include <windows.h>

#include <cstdint>
#include <string>
#include <vector>

namespace settings {

struct Values
{
    int language = 0;         // 0 = follow Windows, 1 = Turkish, 2 = English
    bool autostart = false;   // HKCU ...\Run
    bool notify = true;       // balloon notifications
    bool taskbar = true;      // taskbar widget
    bool allMonitors = true;  // ... on every monitor's taskbar
    bool percentFirst = true; // "%50" or "50%" (default: by language)
    int lowPercent = 15;      // low-battery notification at or below this level
    int lowMinutes = 60;      // ... or when the predicted remaining use is this short
    bool limit80 = false;     // battery care: remind to unplug at 80%
    int pollMinutes = 5;      // engine read interval
    int widgetStyle = 0;      // widget::Style: 0 classic, 1 compact, 2 ring, 3 battery
    bool connBadge = true;    // Bluetooth / receiver badge on the taskbar icons
    bool autoUpdate = true;   // look for updates on GitHub once a day
    int theme = 0;            // the app's windows: 0 = as the taskbar, 1 = light, 2 = dark
    int trayStyle = 0;        // tray icon: 0 = logo with the ring, 1 = the percentage
    bool alertLow = true;     // which notifications (all off with `notify`)
    bool alertFull = true;
    int repeatMinutes = 0;    // repeat the low-battery notification (0 = once)
    bool sound = true;        // notification sound
};

Values Load();
void Save(const Values &v);

// Devices hidden from the taskbar widget (still listed in the panel).
bool HiddenOnTaskbar(const std::string &key);
void SetHiddenOnTaskbar(const std::string &key, bool hidden);

// Pinned devices stay on the taskbar, faded, while they are not connected.
bool Pinned(const std::string &key);
void SetPinned(const std::string &key, bool pinned);

// Per-device choices: an own name (empty = the device's), no notifications, an own low-battery level (0 =
// the general one).
std::wstring DeviceName(const std::string &key);
void SetDeviceName(const std::string &key, const std::wstring &name);
bool Muted(const std::string &key);
void SetMuted(const std::string &key, bool muted);
int DeviceLowPercent(const std::string &key);
void SetDeviceLowPercent(const std::string &key, int percent);

// What the window asks its owner to do: the wParam of `changedMsg`.
enum Request : unsigned { kChanged, kTestNotification, kCheckUpdates, kReportDevice, kOpenData, kOpenLicenses };

// Devices listed in the window.
struct Device
{
    std::string key, name, kind, via;
    bool connected = false;
    int64_t lastSeen = 0;
    int percent = -1;
    bool charging = false;
};

bool Init(HINSTANCE inst, HWND owner, UINT changedMsg);
void Show(const std::vector<Device> &devices, int64_t now); // brings the window up (or to the front)
void UpdateDevices(const std::vector<Device> &devices, int64_t now); // repaint if open

} // namespace settings
