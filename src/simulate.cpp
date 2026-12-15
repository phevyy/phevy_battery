#include "simulate.h"

#include <algorithm>

#include "history.h"

namespace sim {

Output Run(const Config &c)
{
    Output o;
    double lvl = c.startLevel;
    bool charging = false;
    const int64_t tick = 300;
    const int64_t end = c.start + (int64_t)c.days * 86400;
    bool wasOn = false;
    for (int64_t t = c.start; t < end; t += tick)
    {
        double hourOfDay = ((t - c.start) % 86400) / 3600.0;
        bool on;
        if (!c.week.empty())
        {
            int dow = (int)(((t / 86400) + 3) % 7); // 1970-01-01 was a Thursday; 0 = Monday
            on = false;
            for (const auto &session : c.week[dow % c.week.size()])
                if (hourOfDay >= session.first && hourOfDay < session.second) on = true;
        }
        else
        {
            double onTo = c.onFromHour + c.onHoursPerDay;
            on = (hourOfDay >= c.onFromHour && hourOfDay < onTo) || (onTo > 24 && hourOfDay < onTo - 24);
        }
        if (!on)
        {
            if (wasOn && !o.samples.empty())
            {
                Sample s = o.samples.back();
                s.t = t;
                o.samples.push_back(s); // MarkAll on shutdown
            }
            wasOn = false;
            continue;
        }
        wasOn = true;
        double day = (t - c.start) / 86400.0;
        double cap = c.hoursPerCharge + (c.hoursPerChargeEnd - c.hoursPerCharge) * day / c.days;
        if (c.jitter > 0)
        {
            // A repeatable pseudo-random intensity per day.
            uint32_t x = c.seed * 2654435761u ^ (uint32_t)((t - c.start) / 86400) * 2246822519u;
            x ^= x >> 15;
            x *= 2654435761u;
            x ^= x >> 13;
            double u = (x % 10000) / 10000.0;
            cap /= 1 + c.jitter * (2 * u - 1);
        }
        double dtH = tick / 3600.0;
        if (charging)
        {
            lvl += c.chargePerHour * dtH;
            if (lvl >= 100) { lvl = 100; charging = false; }
        }
        else
        {
            lvl -= 100.0 / cap * dtH;
            if (lvl <= c.chargeAt) charging = true;
        }
        Sample s;
        s.t = t;
        s.percent = std::max(0, (int)(lvl / c.step) * c.step);
        s.charging = charging;
        if (o.samples.empty() || history::ShouldAppend(o.samples.back(), s)) o.samples.push_back(s);
    }
    o.end = end;
    o.level = lvl;
    o.charging = charging;
    return o;
}

} // namespace sim
