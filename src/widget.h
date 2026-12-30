#pragma once
// How devices look on the taskbar: one drawing routine shared by the taskbar widget and the live preview in
// the settings window, so the preview is exactly what the taskbar shows.
//
// Styles (per device):
//   Classic  icon, percentage, thin level bar under the number
//   Compact  icon, percentage (colored when low)
//   Ring     small icon and a ring that fills up, the number inside
//   Battery  icon and a small battery that fills up
// Optional connection badge: a tiny Bluetooth / USB receiver mark on the icon's corner.
#include <windows.h>
#include <gdiplus.h>

#include <string>
#include <utility>
#include <vector>

namespace widget {

enum class Style { Classic = 0, Compact = 1, Ring = 2, Battery = 3 };
enum class Conn { Unknown, Bluetooth, Receiver };

// "Bluetooth" -> Bluetooth; "2.4 GHz receiver", "USB dongle", "cable"... -> Receiver.
Conn ConnFromVia(const std::string &via);

struct Item
{
    std::string kind; // mouse, headset, ...
    int percent = -1;
    bool charging = false;
    bool asleep = false;
    Conn conn = Conn::Unknown;
    bool off = false; // pinned and not connected: the icon alone, faded and crossed out
};

struct Look
{
    Style style = Style::Classic;
    bool badge = true;   // connection badge
    bool light = false;  // light taskbar
    float scale = 1;     // DPI scale
};

struct Layout
{
    std::vector<std::pair<float, float>> spans; // x range of each item
    int width = 0;
};

Layout Measure(const std::vector<Item> &items, const Look &look);
// Draws the items left to right from x = 0 in a strip of height H (the caller clears or fills the
// background). `hover` gets the hover wash, -1 for none.
void Draw(Gdiplus::Graphics &g, const std::vector<Item> &items, const Look &look, const Layout &layout, float H,
          int hover);

bool LightTaskbar(); // Windows' "SystemUsesLightTheme" (the taskbar's mode)

} // namespace widget
