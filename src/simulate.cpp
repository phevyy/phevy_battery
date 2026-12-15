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
        double onTo = c.onFromHour + c.onHoursPerDay;
        bool on = (hourOfDay >= c.onFromHour && hourOfDay < onTo) || (onTo > 24 && hourOfDay < onTo - 24);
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
