#include "analytics.h"

#include <algorithm>
#include <cmath>

namespace analytics {

namespace {

struct Segment
{
    size_t a = 0, b = 0; // inclusive sample range
    bool charging = false;
};

// Splits the history into runs of one charging state. A discharge run also ends where the level jumps up
// by 10% or more without a charging sample (the device was charged while we were not watching).
std::vector<Segment> Segments(const std::vector<Sample> &s)
{
    std::vector<Segment> out;
    if (s.empty()) return out;
    size_t a = 0;
    int lastKnown = s[0].percent;
    for (size_t i = 1; i < s.size(); ++i)
    {
        bool boundary = s[i].charging != s[a].charging;
        if (!boundary && !s[i].charging && s[i].percent >= 0 && lastKnown >= 0 && s[i].percent - lastKnown >= 10)
            boundary = true;
        if (boundary)
        {
            out.push_back({a, i - 1, s[a].charging});
            a = i;
        }
        if (s[i].percent >= 0) lastKnown = s[i].percent;
    }
    out.push_back({a, s.size() - 1, s[a].charging});
    return out;
}

double RateOf(const Measured &m) { return m.hours > 0 ? m.delta / m.hours : 0; }

// Rate from the running segment, the device's own history, or a blend that trusts the running segment
// more as it accumulates evidence (fully at `fullTrust` percent).
double Blend(const Measured &cur, bool curOk, const Measured &hist, bool histOk, double fullTrust)
{
    if (curOk && histOk)
    {
        double w = std::min(1.0, cur.delta / fullTrust);
        return w * RateOf(cur) + (1 - w) * RateOf(hist);
    }
    if (curOk) return RateOf(cur);
    if (histOk) return RateOf(hist);
    return 0;
}

double Median(std::vector<double> v)
{
    if (v.empty()) return 0;
    std::sort(v.begin(), v.end());
    size_t n = v.size();
    return n % 2 ? v[n / 2] : (v[n / 2 - 1] + v[n / 2]) / 2;
}

} // namespace

Measured Measure(const std::vector<Sample> &s, size_t first, size_t last, int sign)
{
    Measured m;
    bool started = false;
    int anchorP = 0, lastP = 0;
    double hrs = 0, lastHrs = 0;
    auto flush = [&] {
        if (started)
        {
            double d = sign * (anchorP - lastP);
            if (d > 0 && lastHrs > 0)
            {
                m.delta += d;
                m.hours += lastHrs;
            }
        }
        started = false;
        hrs = lastHrs = 0;
    };
    for (size_t i = first + 1; i <= last && i < s.size(); ++i)
    {
        const Sample &a = s[i - 1];
        const Sample &b = s[i];
        int64_t dt = b.t - a.t;
        bool valid = dt > 0 && dt <= kGapMaxSec && a.connected && b.connected && a.percent >= 0 && b.percent >= 0 &&
                     (sign < 0 || !a.asleep);
        if (!valid)
        {
            flush();
            continue;
        }
        hrs += dt / 3600.0;
        if (b.percent != a.percent)
        {
            if (!started)
            {
                started = true;
                anchorP = lastP = b.percent;
                hrs = lastHrs = 0;
            }
            else
            {
                lastP = b.percent;
                lastHrs = hrs;
            }
        }
    }
    flush();
    return m;
}

Insight Analyze(const std::vector<Sample> &h, int64_t now)
{
    Insight r;
    if (h.empty()) return r;

    const Sample &last = h.back();
    r.charging = last.charging;
    r.connected = last.connected;
    for (size_t i = h.size(); i-- > 0;)
        if (h[i].percent >= 0) { r.percent = h[i].percent; break; }

    // Rates from the running segment and from recent history.
    const int64_t dischargeHistFrom = now - 30 * 86400LL;
    const int64_t chargeHistFrom = now - 60 * 86400LL;
    Measured cur, hist, chCur, chHist;
    std::vector<double> capacities; // active hours per 100%, completed discharges in order
    std::vector<Segment> segs = Segments(h);
    for (size_t k = 0; k < segs.size(); ++k)
    {
        const Segment &sg = segs[k];
        bool isLast = k + 1 == segs.size();
        Measured m = Measure(h, sg.a, sg.b, sg.charging ? -1 : +1);
        if (!sg.charging)
        {
            if (isLast) cur = m;
            else
            {
                if (h[sg.b].t >= dischargeHistFrom) { hist.delta += m.delta; hist.hours += m.hours; }
                if (m.delta >= 15 && m.hours >= 1) capacities.push_back(100.0 * m.hours / m.delta);
            }
        }
        else
        {
            if (isLast) chCur = m;
            else if (h[sg.b].t >= chargeHistFrom) { chHist.delta += m.delta; chHist.hours += m.hours; }
        }
    }

    // Discharge rate and remaining time.
    double rate = Blend(cur, cur.delta >= 3 && cur.hours >= 0.25, hist, hist.delta >= 10 && hist.hours >= 1, 25);
    if (rate > 0)
    {
        rate = std::max(0.05, std::min(200.0, rate));
        r.drainPerHour = rate;
        r.fullChargeHours = 100.0 / rate;
        if (!r.charging && r.percent >= 0) r.remainingHours = r.percent / rate;
    }

    // Calendar estimate: how fast the level really fell over the last week, idle days included.
    if (!r.charging && r.percent >= 0)
    {
        int64_t from = std::max(now - 7 * 86400LL, h.front().t);
        double drop = 0, chargingSec = 0;
        int lastKnown = -1;
        bool lastCharging = false;
        for (size_t i = 0; i < h.size(); ++i)
        {
            const Sample &b = h[i];
            if (i > 0 && h[i - 1].charging && b.t > from && b.t - h[i - 1].t <= kGapMaxSec)
                chargingSec += b.t - std::max(h[i - 1].t, from);
            if (b.percent < 0) continue;
            if (b.t > from && lastKnown >= 0 && !lastCharging && !b.charging && b.percent < lastKnown)
                drop += lastKnown - b.percent;
            lastKnown = b.percent;
            lastCharging = b.charging;
        }
        double days = (now - from) / 86400.0 - chargingSec / 86400.0;
        if (days >= 0.75 && drop >= 5)
        {
            r.remainingDays = r.percent / (drop / days);
            // Real life can't drain faster than continuous use.
            if (r.remainingHours > 0) r.remainingDays = std::max(r.remainingDays, r.remainingHours / 24.0);
        }
    }

    // Time to full.
    if (r.charging && r.percent >= 0)
    {
        if (r.percent >= 100) r.toFullHours = 0;
        else
        {
            double cr = Blend(chCur, chCur.delta >= 3 && chCur.hours >= 0.1, chHist,
                              chHist.delta >= 10 && chHist.hours >= 0.25, 15);
            if (cr > 0) r.toFullHours = (100 - r.percent) / std::min(cr, 600.0);
        }
    }

    // Health: hours per full charge now vs. when we first learned the device.
    r.healthSegments = (int)capacities.size();
    if (r.healthSegments >= kHealthMinSegments)
    {
        size_t k = std::min<size_t>(3, capacities.size() / 2);
        std::vector<double> first(capacities.begin(), capacities.begin() + k);
        std::vector<double> recent(capacities.end() - k, capacities.end());
        double base = Median(first);
        if (base > 0) r.healthPct = std::max(1, std::min(100, (int)std::lround(100 * Median(recent) / base)));
    }

    // Equivalent full cycles.
    {
        double total = 0;
        int lastKnown = -1;
        bool lastCharging = false;
        for (const Sample &x : h)
        {
            if (x.percent < 0) continue;
            if (lastKnown >= 0 && !lastCharging && !x.charging && x.percent < lastKnown) total += lastKnown - x.percent;
            lastKnown = x.percent;
            lastCharging = x.charging;
        }
        r.cycles = total / 100.0;
    }
    return r;
}

} // namespace analytics
