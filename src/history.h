#pragma once
// Battery history on disk: one small append-only CSV per device under %LOCALAPPDATA%\PhevyBattery\history.
// A sample is written only when something changes, plus a heartbeat every 30 minutes, so a year of a
// device is a few hundred KB at most.
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "model.h"

namespace history {

constexpr int64_t kHeartbeatSec = 30 * 60;
constexpr int64_t kKeepDays = 400;   // older samples are dropped when a file is compacted
constexpr int64_t kMemoryDays = 180; // samples kept in memory for analysis
// A device that drops out of a complete (engine) poll is first taken as asleep: a sleeping mouse stops
// answering its receiver. Only after this long without a reading is it recorded as disconnected.
constexpr int64_t kAsleepGraceSec = 30 * 60;
// Some devices report a wrong level now and then (10% -> 1% -> 10%). A change this big without charging,
// between two reads close together, is shown only when a later read says the same.
constexpr int kJumpPct = 8;
constexpr int64_t kConfirmAfterSec = 20; // one poll delivers the same Bluetooth read twice, seconds apart

// Should `next` be appended after `last`?
inline bool ShouldAppend(const Sample &last, const Sample &next)
{
    return next.percent != last.percent || next.charging != last.charging || next.connected != last.connected ||
           next.asleep != last.asleep || next.t - last.t >= kHeartbeatSec;
}

struct Device
{
    DeviceReading info;            // last reading (name, kind, via, levelText...)
    std::vector<Sample> samples;   // oldest first
    int64_t lastSeen = 0;          // last time it was in a poll
    bool doubt = false;            // the last complete poll said "asleep / unreadable / gone": not believed yet
    int heldPercent = -1;          // a sudden jump waiting for a second read
    int64_t heldAt = 0;
};

class Store
{
public:
    explicit Store(std::wstring dir) : dir_(std::move(dir)) {}

    void Load(int64_t now);
    // Records one poll. With `complete` (the engine lists every device), devices known from before but
    // missing from the poll are written as asleep, and as disconnected once they have been missing for
    // kAsleepGraceSec; a partial list (BatteryHub's snapshot) never changes devices it does not list.
    // A device that was awake and is suddenly asleep, unreadable or missing in a complete poll is not
    // believed the first time (a busy PC can make the engine miss an answer): its state is kept and
    // Record returns true, asking for a confirming poll soon. The second such poll in a row is believed.
    // A sudden jump of the level (kJumpPct) is held back the same way.
    bool Record(const std::vector<DeviceReading> &devices, int64_t now, bool complete);
    // Writes the current state of every connected device right now (before sleep / shutdown), so the
    // time the PC is off is never mistaken for active time.
    // A device known to be gone right now (Bluetooth turned off): no confirmation, no asleep grace.
    void Disconnect(const std::string &key, int64_t now);
    // Its receiver was plugged back in, or it just woke up: shown as awake at once with the last level, until
    // the engine reads it.
    void Reconnect(const std::string &key, int64_t now);
    void MarkAll(int64_t now);
    // Adds history without touching disk (demo mode).
    void Inject(const DeviceReading &info, std::vector<Sample> samples);

    std::map<std::string, Device> &Devices() { return devices_; }
    const std::wstring &Dir() const { return dir_; }

private:
    void Append(Device &d, const Sample &s, bool force);
    void SaveIndex();
    std::wstring FileFor(const std::string &key) const;

    std::wstring dir_;
    std::map<std::string, Device> devices_;
    bool readOnly_ = false;
};

} // namespace history
