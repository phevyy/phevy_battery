#pragma once
// Where battery readings come from. Phevy Battery does not talk to devices itself (yet): it uses the
// unmodified BatteryHub program (GPL-3.0, shipped next to it in engine\) as a separate process and reads
// its documented JSON output. Two ways:
//   * Engine: run `engine\BatteryHub.exe --json` at idle priority, without a window, and read stdout.
//     Lists every device, connected or not: the only source that may decide a device is gone.
//   * Snapshot: when the BatteryHub app is running it keeps %LOCALAPPDATA%\WirelessBattery\status.json up
//     to date. Reading it costs ~1 ms, but it only holds the devices BatteryHub's own widget shows, so a
//     device missing from it is NOT disconnected.
#include <string>
#include <vector>

#include "model.h"

namespace source {

enum class Kind { None, HubSnapshot, Engine, Bluetooth };

struct Result
{
    std::vector<std::string> btKeys; // the devices our own Bluetooth reader listed (quick result only)
    bool ok = false;
    Kind kind = Kind::None;
    std::vector<DeviceReading> devices;
    std::wstring error; // shown in the panel when !ok
};

// Blocking (up to timeoutMs); call from a worker thread.
Result RunEngine(const std::wstring &engineExe, unsigned timeoutMs);
// Fails quietly (ok = false, no error) when BatteryHub is not running.
Result ReadSnapshot();

// Parses either the `--json` array or the status.json document.
bool ParseDevicesJson(const std::string &text, std::vector<DeviceReading> &out);

} // namespace source
