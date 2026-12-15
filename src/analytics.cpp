#include "analytics.h"

#include <algorithm>
#include <cmath>
#include <map>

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

Measured Measure(const std::vector<Sample> &s, size_t first, size_t last, int sign, std::vector<Measured> *runs)
{
    Measured m;
    bool started = false;
    int anchorP = 0, lastP = 0;
    int64_t anchorT = 0;
    double hrs = 0, lastHrs = 0;
    auto flush = [&] {
        if (started)
        {
            double d = sign * (anchorP - lastP);
            if (d > 0 && lastHrs > 0)
            {
                m.delta += d;
                m.hours += lastHrs;
                if (runs) runs->push_back({d, lastHrs, anchorT});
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
                anchorT = b.t;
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

namespace {

int64_t FloorDiv(int64_t a, int64_t b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }

// Hour of the week (0 = Monday 00:00) of a unix time in local time.
int HourOfWeek(int64_t t, int tz)
{
    int64_t local = t + tz, days = FloorDiv(local, 86400);
    int dow = (int)(((days + 3) % 7 + 7) % 7); // 1970-01-01 was a Thursday
    return dow * 24 + (int)((local - days * 86400) / 3600);
}

// Start of the next local hour after t.
int64_t NextHour(int64_t t, int tz) { return (FloorDiv(t + tz, 3600) + 1) * 3600 - tz; }

} // namespace

Profile UsageProfile(const std::vector<Sample> &h, int64_t now, int tz)
{
    Profile p;
    if (h.empty()) return p;
    const int64_t from = std::max(h.front().t, now - 28 * 86400LL);
    const double spanDays = (now - from) / 86400.0;
    if (spanDays < 2) return p;
    auto weight = [&](int64_t t) { return std::pow(0.8, (now - t) / (7 * 86400.0)); }; // recent weeks count more
    double actW[168] = {}, expW[168] = {}, actD[24] = {}, expD[24] = {};
    // Exposure: how much of each hour of the week the window contains.
    for (int64_t t = from; t < now;)
    {
        int64_t next = std::min(now, NextHour(t, tz));
        double w = weight(t) * (next - t);
        int b = HourOfWeek(t, tz);
        expW[b] += w;
        expD[b % 24] += w;
        t = next;
    }
    // Active use: connected, awake, discharging, with the app watching.
    double total = 0;
    for (size_t i = 1; i < h.size(); ++i)
    {
        const Sample &a = h[i - 1], &b = h[i];
        if (b.t <= from || b.t - a.t > kGapMaxSec || !a.connected || a.asleep || a.charging) continue;
        for (int64_t t = std::max(a.t, from), e = std::min(b.t, now); t < e;)
        {
            int64_t next = std::min(e, NextHour(t, tz));
            double w = weight(t) * (next - t);
            int bin = HourOfWeek(t, tz);
            actW[bin] += w;
            actD[bin % 24] += w;
            total += next - t;
            t = next;
        }
    }
    if (total < 3 * 3600) return p;
    // Few weeks of data: lean on the hour-of-day profile; three weeks and more: the hour of the week.
    const double alpha = std::min(1.0, spanDays / 21.0);
    for (int b = 0; b < 168; ++b)
    {
        double pd = expD[b % 24] > 0 ? actD[b % 24] / expD[b % 24] : 0;
        double pw = expW[b] > 0 ? actW[b] / expW[b] : pd;
        p.week[b] = std::max(0.0, std::min(1.0, alpha * pw + (1 - alpha) * pd));
        p.hoursPerWeek += p.week[b];
    }
    p.ok = p.hoursPerWeek >= 0.5;
    return p;
}

int64_t ProjectEmpty(const Profile &p, int64_t now, int tz, double need)
{
    if (need <= 0) return now;
    if (!p.ok) return -1;
    double acc = 0;
    for (int64_t t = now, horizon = now + 30 * 86400LL; t < horizon;)
    {
        int64_t next = NextHour(t, tz);
        double share = p.week[HourOfWeek(t, tz)], dtH = (next - t) / 3600.0;
        if (share > 0 && acc + share * dtH >= need) return t + (int64_t)((need - acc) / share * 3600);
        acc += share * dtH;
        t = next;
    }
    return -1;
}

Insight Analyze(const std::vector<Sample> &h, int64_t now, int tz)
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
    std::vector<Measured> sessions; // uninterrupted discharge stretches of the last 30 days
    std::vector<Measured> completed; // completed discharges of the last 30 days
    std::vector<Segment> segs = Segments(h);
    for (size_t k = 0; k < segs.size(); ++k)
    {
        const Segment &sg = segs[k];
        bool isLast = k + 1 == segs.size();
        bool recent = h[sg.b].t >= dischargeHistFrom;
        Measured m = Measure(h, sg.a, sg.b, sg.charging ? -1 : +1, !sg.charging && recent ? &sessions : nullptr);
        if (!sg.charging)
        {
            if (isLast) cur = m;
            else
            {
                if (recent)
                {
                    hist.delta += m.delta;
                    hist.hours += m.hours;
                    if (m.delta >= 15 && m.hours >= 1) completed.push_back(m);
                }
                if (m.delta >= 15 && m.hours >= 1) capacities.push_back(100.0 * m.hours / m.delta);
            }
        }
        else
        {
            if (isLast) chCur = m;
            else if (h[sg.b].t >= chargeHistFrom) { chHist.delta += m.delta; chHist.hours += m.hours; }
        }
    }

    // Reporting step: the typical size of one level change (1% or 10% devices...).
    double q = 1;
    {
        std::vector<double> steps;
        int prevP = -1;
        bool prevCharging = false;
        for (const Sample &x : h)
        {
            if (x.percent < 0) continue;
            if (prevP >= 0 && x.percent != prevP && !x.charging && !prevCharging) steps.push_back(std::abs(x.percent - prevP));
            prevP = x.percent;
            prevCharging = x.charging;
        }
        if (!steps.empty()) q = std::max(1.0, Median(steps));
    }

    // How much the drain rate varies. The unit is a day: the sessions of one day tend to drain alike (a day
    // of gaming, a day of office work), so days, not hours, are what average out. kappa2 is the relative
    // variance of a rate measured over T hours times T; a rate measured over T hours varies by
    // kappa2 / max(T, dayHours), never less than a single day's variation. Learned from days of use (or, for
    // coarse devices with few usable days, from whole discharges), pulled toward a prior while data is scarce.
    const double priorKappa2 = 0.3 * 0.3 * 5; // ~30% between days of 5 active hours
    double kappa2 = priorKappa2, dayHours = 5;
    {
        std::map<int64_t, Measured> byDay;
        for (const Measured &m : sessions)
        {
            Measured &d = byDay[FloorDiv(m.start + tz, 86400)];
            d.delta += m.delta;
            d.hours += m.hours;
        }
        std::vector<Measured> obs;
        for (const auto &kv : byDay)
            if (kv.second.hours >= 1 && kv.second.delta >= 3 * q) obs.push_back(kv.second);
        if (obs.size() < 5) obs = completed;
        if (obs.size() >= 3)
        {
            double hours = 0, delta = 0;
            for (const Measured &m : obs) { hours += m.hours; delta += m.delta; }
            double mean = delta / hours, sum = 0;
            for (const Measured &m : obs)
            {
                double dev = (m.delta / m.hours - mean) / mean;
                sum += dev * dev * m.hours;
            }
            int n = (int)obs.size();
            kappa2 = (sum / (n - 1) * n + priorKappa2 * 2) / (n + 2);
            dayHours = std::max(1.0, hours / n);
        }
    }

    // Discharge rate: the running discharge and the recent history, each weighted by how well it is known
    // (inverse variance). History also allows for real change over weeks (wear, new habits): 15%.
    const double drift2 = 0.15 * 0.15;
    bool curOk = cur.delta >= 3 && cur.hours >= 0.25, histOk = hist.delta >= 10 && hist.hours >= 1;
    double varCur = kappa2 / std::max(cur.hours, dayHours), varHist = kappa2 / std::max(hist.hours, dayHours) + drift2;
    double rate = 0, relVarRate = 0;
    if (curOk && histOk)
    {
        double wc = 1 / varCur, wh = 1 / varHist;
        rate = (RateOf(cur) * wc + RateOf(hist) * wh) / (wc + wh);
        relVarRate = 1 / (wc + wh);
    }
    else if (curOk) { rate = RateOf(cur); relVarRate = varCur; }
    else if (histOk) { rate = RateOf(hist); relVarRate = varHist; }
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

    // Confidence range of the remaining time (~80%), combining (as variances) how well the rate is known,
    // how much the coming R hours of use may differ from it, and where in its reporting step the true level
    // lies (uniform over one step).
    if (r.remainingHours > 0)
    {
        const double R = r.remainingHours;
        double stepRel = q / std::sqrt(12.0) / std::max(1, r.percent);
        double sigma = std::min(0.6, std::sqrt(relVarRate + kappa2 / std::max(R, dayHours) + stepRel * stepRel));
        const double z = 1.28;
        r.remainingHoursLo = R / (1 + z * sigma);
        r.remainingHoursHi = R / std::max(0.4, 1 - z * sigma);
    }

    // When it runs out, following the device's usage habits.
    if (r.remainingHours > 0 && !r.charging)
    {
        Profile prof = UsageProfile(h, now, tz);
        int64_t at = ProjectEmpty(prof, now, tz, r.remainingHours);
        if (at > 0)
        {
            r.habits = true;
            r.emptyAt = at;
            r.emptyAtLo = ProjectEmpty(prof, now, tz, r.remainingHoursLo);
            r.emptyAtHi = ProjectEmpty(prof, now, tz, r.remainingHoursHi);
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
