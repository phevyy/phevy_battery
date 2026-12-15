#pragma once
// The card that appears when the mouse rests on a device in the taskbar widget: name and connection,
// a big percentage with a status chip, a gradient level bar, three tiles (remaining time, health,
// runtime of a full charge) and a 24-hour chart with grid, axis labels and a "now" marker.
// A layered window with its own soft shadow and a short fade-in; it never takes focus or clicks.
#include <windows.h>

#include <cstdint>
#include <string>

#include "panel.h"

namespace hovercard {

bool Init(HINSTANCE inst);
// Shows the card for `row` above `anchor` (screen rect of the device in the widget). When the card is
// hidden it appears after a short delay, so sweeping the mouse across the taskbar does not flash it.
void Show(const panel::Row &row, int64_t now, const RECT &anchor);
// New data for the device on the card (no-op when hidden or showing another device).
void Update(const panel::Row &row, int64_t now);
void Hide();
const std::string &Key(); // device on the card; empty when hidden

} // namespace hovercard
