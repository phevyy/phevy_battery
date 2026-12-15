#pragma once
// Battery predictions and health from a device's history. Pure functions, no Windows code, so they
// can be unit-tested with synthetic histories.
//
// Ideas:
//  * "Active time" is time the device was connected and awake while the app was watching. Gaps longer
//    than kGapMaxSec (PC off / asleep / app closed) are not active time.
//  * Many devices report coarse levels (10% steps). A drop is only measured between two *level changes*
//    (transitions): from the moment level A first appears to the moment level B first appears, the
//    battery fell by A-B. The partial step since the last change is ignored, which keeps the rate
//    unbiased for coarse and fine devices alike.
//  * Remaining time blends the rate of the current discharge with the device's recent history, so a
//    prediction is available right after a charge and gets more personal as the battery drains.
//  * Health compares how many active hours a full charge lasts now with what it lasted when we first
//    learned the device ("hours per 100%"), over completed discharges that used at least 15%.
//  * Usage habits: for each of the 168 hours of the week, how much of that hour the device is in use (recent
//    weeks count more; while there are few weeks, the hour-of-day profile fills in). Spreading the remaining
//    active hours over that calendar gives the time it runs out ("Thursday ~15:00").
//  * Confidence: the remaining time comes with a range. Its width comes from how much the drain rate varies
//    between use sessions, how much has been measured so far, and the level's reporting step.
#include <cstdint>
#include <vector>

#include "model.h"

namespace analytics {

constexpr int64_t kGapMaxSec = 45 * 60;      // longer gaps are not active time
constexpr int kHealthMinSegments = 4;         // completed discharges needed for a health figure

struct Insight
{
    int percent = -1;
    bool charging = false;
    bool connected = false;

    // Discharge
    double drainPerHour = 0;       // % per active hour, 0 = unknown
    double remainingHours = -1;    // active hours left, -1 = unknown
    double remainingDays = -1;     // calendar days left (from the last week's real-life drain), -1 = unknown
    double fullChargeHours = -1;   // active hours a full charge lasts (100 / rate)
    double remainingHoursLo = -1;  // ~80% range of remainingHours
    double remainingHoursHi = -1;
    int64_t emptyAt = -1;          // when it runs out, from the usage habits (unix time), -1 = unknown
    int64_t emptyAtLo = -1, emptyAtHi = -1; // ... earliest / latest (from the range above)
    bool habits = false;           // usage habits learned (emptyAt comes from them)

    // Charge
    double toFullHours = -1;       // -1 = unknown

    // Health
    int healthPct = -1;            // -1 = still learning
    int healthSegments = 0;        // completed discharges measured so far
    double cycles = 0;             // equivalent full cycles seen (total % discharged / 100)
};

// tzOffsetSec: local time minus UTC, for the hour-of-week usage profile.
Insight Analyze(const std::vector<Sample> &history, int64_t now, int tzOffsetSec = 0);

// Helpers exposed for tests.
struct Measured
{
    double delta = 0; // percent fallen (discharge) or risen (charge) between transitions
    double hours = 0; // active hours between the first and last transition
    int64_t start = 0; // when it started (runs only)
};
// Measures samples [first, last] (inclusive) of one charging state. sign = +1 for discharge, -1 for charge.
// `runs` (optional) receives each uninterrupted stretch separately.
Measured Measure(const std::vector<Sample> &s, size_t first, size_t last, int sign,
                 std::vector<Measured> *runs = nullptr);

// Share of each hour of the week (0 = Monday 00:00 local) the device is in active use.
struct Profile
{
    double week[168] = {};
    double hoursPerWeek = 0;
    bool ok = false;
};
Profile UsageProfile(const std::vector<Sample> &history, int64_t now, int tzOffsetSec);
// When `activeHours` of use will have passed, following the profile; -1 if not within 30 days.
int64_t ProjectEmpty(const Profile &p, int64_t now, int tzOffsetSec, double activeHours);

} // namespace analytics
