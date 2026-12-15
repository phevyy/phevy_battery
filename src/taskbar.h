#pragma once
// Battery levels right on the taskbar, left of the notification area: per device an icon, the percentage
// and a thin level bar under it. A transparent (per-pixel alpha) child window of the taskbar; on Windows 10
// the task list is narrowed by the widget's width so app buttons never slide under it, and restored on exit.
#include <windows.h>

#include <string>
#include <vector>

namespace taskbar {

struct Item
{
    std::string kind; // mouse, headset, ...
    int percent = -1;
    bool charging = false;
    bool asleep = false;
};

// Posted to owner: clickMsg on a click (wParam 0 = left, 1 = right); hoverMsg when the device under the
// mouse changes (wParam = item index, or -1 when the mouse left the widget).
bool Init(HINSTANCE inst, HWND owner, UINT clickMsg, UINT hoverMsg);
void SetItems(const std::vector<Item> &items);
void SetEnabled(bool on);
void OnTaskbarCreated(); // Explorer restarted: the widget died with the old taskbar
void Shutdown();         // removes the widget and gives the taskbar its space back
RECT ScreenRect();       // for anchoring the panel; empty when hidden
RECT ItemScreenRect(int index);

} // namespace taskbar
