#pragma once
// "My device is missing": a plain text report the user can read and attach to a GitHub issue. It is only
// written to disk, never sent. It holds no serial numbers or Bluetooth addresses; names are given for the
// devices the app already shows and for USB devices (their product names).
#include <string>
#include <vector>

#include "model.h"

namespace report {

// "046D:C547" from a Windows instance id (USB\VID_046D&PID_C547\..., or a Bluetooth HID id with
// VID&02046D_PID&B023); empty when it has none. Everything else in the id is dropped.
std::string VidPid(const std::wstring &instanceId);

// Writes the report (UTF-8 with BOM) to `path`. `devices` are the devices the app knows about.
bool Write(const std::wstring &path, const std::vector<DeviceReading> &devices, const std::string &version);

} // namespace report
