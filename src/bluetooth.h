#pragma once
// Our own Bluetooth battery reader (no engine involved). Written from Windows' documented configuration
// manager API and device properties only.
//
// Classic Bluetooth headsets report their battery over the Hands-Free Profile; Windows stores the last
// value it got on the device's Hands-Free node (BTHENUM\{0000111E-...}) as a byte property, the same one
// Settings > Bluetooth shows. The device's main node (BTHENUM\DEV_<address>) carries its name and whether
// it is connected. Both share a container id, which also makes the device key ("bt:{container}").
//
// Reading is a property lookup over a few dozen device nodes: a few milliseconds, no radio traffic.
#include <vector>

#include "model.h"

namespace bluetooth {

// Every paired classic Bluetooth device that has a Hands-Free battery level, connected or not.
std::vector<DeviceReading> Read();

} // namespace bluetooth
