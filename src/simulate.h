#pragma once
// Simulated device histories, recorded exactly like the app records real ones (poll every 5 minutes
// while the PC is on, write on change or heartbeat, mark all when the PC goes off). Used by the unit
// tests and by --demo.
#include <cstdint>
#include <utility>
#include <vector>

#include "model.h"

namespace sim {

struct Config
{
    int64_t start = 1767225600;    // 2026-01-01 00:00 UTC
    int days = 30;
    double hoursPerCharge = 40;    // runtime of a full charge at the start
    double hoursPerChargeEnd = 40; // ... and at the end (linear wear)
    int step = 1;                  // reporting granularity in %
    double onFromHour = 18;        // PC is on daily from this hour (UTC)
    double onHoursPerDay = 8;      // ... for this long
    double chargePerHour = 60;
    int chargeAt = 15;             // plugged in at or below this level
    double startLevel = 100;
    // Optional weekly schedule replacing onFromHour/onHoursPerDay: week[0] = Monday ... week[6] = Sunday,
    // each a list of {fromHour, toHour} sessions (times are UTC, which the tests use as local time).
    std::vector<std::vector<std::pair<double, double>>> week;
    double jitter = 0;  // day-to-day usage intensity: each day drains faster or slower by up to this fraction
    unsigned seed = 1;
};

struct Output
{
    std::vector<Sample> samples;
    int64_t end = 0;      // simulation end time
    double level = 0;     // true level at the end
    bool charging = false;
};

Output Run(const Config &c);

} // namespace sim
