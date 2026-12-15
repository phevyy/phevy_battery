#pragma once
// The pop-up panel shown when the tray icon is clicked: one card per device with its level,
// remaining-time prediction, battery health and a 48-hour sparkline.
#include <windows.h>

#include <cstdint>
#include <string>
#include <vector>

#include "analytics.h"
#include "model.h"

namespace panel {

constexpr UINT kCmdRefresh = 40001;  // WM_COMMAND sent to the owner when ↻ is clicked
constexpr UINT kCmdSettings = 40002; // ... and when ⚙ is clicked

struct Row
{
    DeviceReading info;
    analytics::Insight insight;
    std::vector<Sample> spark; // last 48 h
    int64_t lastSeen = 0;
};

struct Model
{
    std::vector<Row> rows;
    std::wstring status;  // header subtitle
    bool busy = false;    // a poll is running
    int64_t now = 0;
};

// Wording shared with the hover card.
std::wstring PercentText(int p);            // "%50" or "50%" (settings)
std::wstring PredictionText(const Row &r);  // "≈ 5 sa kullanım · ≈ 2 gün yeter" / "Dolmasına ≈ 40 dk"
std::wstring HealthText(const Row &r);

bool Init(HINSTANCE inst); // registers the class, starts GDI+
void Shutdown();
HWND Create(HWND owner, const Model *model);
// Shows the panel next to the tray icon (anchor = icon rect in screen coordinates; empty = bottom right).
void Show(HWND panel, const RECT &anchor);
void Hide(HWND panel);
bool Visible(HWND panel);
void Refresh(HWND panel); // the model changed: resize and repaint if visible
// Tick of the last time the panel hid because it lost focus (a click on the tray icon must not reopen it).
ULONGLONG LastAutoHideTick();

} // namespace panel
