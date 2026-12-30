#pragma once
// The tray and widget menu, drawn in the panel's look: the logo and the connected devices' levels on top,
// then the commands with icons. A click or Enter sends WM_COMMAND with the item's id to the owner.
#include <windows.h>

#include <string>
#include <vector>

namespace menu {

struct Device
{
    std::string kind; // mouse, headset, ... (picks the icon)
    std::wstring name;
    int percent = -1;
    bool charging = false;
};

enum class Style { Normal, Accent, Danger };

struct Item
{
    UINT id;
    const wchar_t *glyph; // Segoe MDL2 Assets
    std::wstring text;
    bool separator = false; // a line above this item
    Style style = Style::Normal;
};

// Opens at the mouse pointer. GDI+ must be running.
void Show(HINSTANCE inst, HWND owner, const std::wstring &version, std::vector<Device> devices,
          std::vector<Item> items);
void Hide();

} // namespace menu
