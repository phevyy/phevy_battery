#pragma once
// Settings: stored under HKCU\Software\PhevyBattery, edited in a window drawn like the panel.
// Every change is applied at once (no Save button): the window posts `changedMsg` to its owner.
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
    bool percentFirst = true; // "%50" or "50%" (default: by language)
    int lowPercent = 15;      // low-battery notification at or below this level
    int lowMinutes = 60;      // ... or when the predicted remaining use is this short
    bool limit80 = false;     // battery care: remind to unplug at 80%
    int pollMinutes = 5;      // engine read interval
    int widgetStyle = 0;      // widget::Style: 0 classic, 1 compact, 2 ring, 3 battery
    bool connBadge = true;    // Bluetooth / receiver badge on the taskbar icons
    bool autoUpdate = true;   // look for updates on GitHub once a day
};

Values Load();
void Save(const Values &v);

// Devices hidden from the taskbar widget (still listed in the panel).
bool HiddenOnTaskbar(const std::string &key);
void SetHiddenOnTaskbar(const std::string &key, bool hidden);

// Devices listed in the window.
struct Device
{
    std::string key, name, kind, via;
    bool connected = false;
    int64_t lastSeen = 0;
};

bool Init(HINSTANCE inst, HWND owner, UINT changedMsg);
void Show(const std::vector<Device> &devices, int64_t now); // brings the window up (or to the front)
void UpdateDevices(const std::vector<Device> &devices, int64_t now); // repaint if open

} // namespace settings
