#pragma once
#include <cstdint>
#include <string>

// One device as the engine reports it in a poll. Strings are UTF-8.
struct DeviceReading
{
    std::string key;  // stable id, e.g. "xenta:FA60" or "bt:{...}"
    std::string name; // "Attack Shark X6 / R1"
    std::string kind; // mouse, headset, keyboard, controller, ...
    std::string via;  // "2.4 GHz receiver", "Bluetooth", ...
    std::string levelText; // for devices that only report coarse levels ("High")
    int percent = -1;      // -1: unknown
    bool charging = false;
    bool asleep = false;
    bool connected = true;
};

// One stored history point.
struct Sample
{
    int64_t t = 0;     // unix seconds
    int percent = -1;  // -1: unknown
    bool charging = false;
    bool connected = true;
    bool asleep = false;
};
