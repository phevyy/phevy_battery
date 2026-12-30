// Unit tests: analytics on simulated device histories, JSON parsing of both engine formats.
// Build and run: build.bat test
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "../src/analytics.h"
#include "../src/history.h"
#include "../src/report.h"
#include <windows.h>
#include "../src/simulate.h"
#include "../src/source.h"
#include "../src/text.h"
#include "../src/update.h"

static int g_failed = 0, g_passed = 0;

#define CHECK(cond, ...)                                                                                     \
    do {                                                                                                     \
        if (cond) ++g_passed;                                                                                \
        else {                                                                                               \
            ++g_failed;                                                                                      \
            printf("FAIL %s:%d  %s\n      ", __FILE__, __LINE__, #cond);                                     \
            printf(__VA_ARGS__);                                                                             \
            printf("\n");                                                                                    \
        }                                                                                                    \
    } while (0)

static bool Near(double v, double want, double tolFrac) { return std::fabs(v - want) <= std::fabs(want) * tolFrac; }

// ---- simulator (shared with --demo) ---------------------------------------------------------------------

using Sim = sim::Config;
static const int64_t kStart = 1767225600; // 2026-01-01 00:00 UTC

static std::vector<Sample> Simulate(const Sim &c, int64_t *endTime = nullptr)
{
    sim::Output o = sim::Run(c);
    if (endTime) *endTime = o.end;
    return o.samples;
}

// ---- tests ---------------------------------------------------------------------------------------------

static void TestSteadyDevice()
{
    Sim c;
    int64_t end;
    auto h = Simulate(c, &end);
    auto r = analytics::Analyze(h, end);
    CHECK(Near(r.drainPerHour, 2.5, 0.06), "rate %.3f, want 2.5", r.drainPerHour);
    CHECK(Near(r.fullChargeHours, 40, 0.06), "full %.2f h, want 40", r.fullChargeHours);
    CHECK(r.healthSegments >= 4, "segments %d", r.healthSegments);
    CHECK(r.healthPct >= 95, "health %d, want ~100", r.healthPct);
    if (!r.charging)
    {
        CHECK(Near(r.remainingHours, r.percent / 2.5, 0.08), "remaining %.2f h at %d%%", r.remainingHours, r.percent);
        // 8 h/day x 2.5 %/h = 20 %/day
        CHECK(Near(r.remainingDays, r.percent / 20.0, 0.2), "days %.2f at %d%%, want %.2f", r.remainingDays,
              r.percent, r.percent / 20.0);
    }
    // 30 days x 20 %/day = 600 % discharged = ~6 cycles
    CHECK(Near(r.cycles, 6, 0.1), "cycles %.2f", r.cycles);
}

static void TestCoarseLevels()
{
    Sim c;
    c.step = 10;
    int64_t end;
    auto h = Simulate(c, &end);
    auto r = analytics::Analyze(h, end);
    CHECK(Near(r.drainPerHour, 2.5, 0.15), "coarse rate %.3f, want 2.5", r.drainPerHour);
    CHECK(r.healthPct >= 90, "coarse health %d", r.healthPct);
}

static void TestWear()
{
    Sim c;
    c.days = 120;
    c.hoursPerCharge = 40;
    c.hoursPerChargeEnd = 30; // 25% less runtime by the end
    int64_t end;
    auto h = Simulate(c, &end);
    auto r = analytics::Analyze(h, end);
    // First discharges ~39.5 h, last ones ~30.5 h -> ~77%
    CHECK(r.healthPct >= 70 && r.healthPct <= 84, "wear health %d, want ~77", r.healthPct);
    CHECK(Near(r.fullChargeHours, 30.5, 0.1), "worn full %.2f h", r.fullChargeHours);
}

static void TestCharging()
{
    // Stop the simulation while charging: 2 days at 30 h/charge, 12 h a day, drained hard.
    Sim c;
    c.hoursPerCharge = c.hoursPerChargeEnd = 10;
    c.onHoursPerDay = 12;
    c.days = 6;
    c.chargePerHour = 50;
    int64_t end;
    auto h = Simulate(c, &end);
    // Find the last charging moment and analyze there.
    size_t idx = 0;
    for (size_t i = 0; i < h.size(); ++i)
        if (h[i].charging && h[i].percent >= 40 && h[i].percent <= 60) idx = i;
    CHECK(idx > 0, "no charging sample found");
    std::vector<Sample> part(h.begin(), h.begin() + idx + 1);
    auto r = analytics::Analyze(part, part.back().t);
    CHECK(r.charging, "should be charging");
    double want = (100 - r.percent) / 50.0;
    CHECK(Near(r.toFullHours, want, 0.15), "toFull %.2f h at %d%%, want %.2f", r.toFullHours, r.percent, want);
}

static void TestLearning()
{
    Sim c;
    c.days = 1;
    c.onHoursPerDay = 1; // only one hour of data
    int64_t end;
    auto h = Simulate(c, &end);
    auto r = analytics::Analyze(h, end);
    CHECK(r.healthPct == -1, "health should be learning, got %d", r.healthPct);
    CHECK(r.remainingDays < 0, "calendar estimate needs a day, got %.2f", r.remainingDays);
    // 1 h at 2.5 %/h = 2.5 % drop: below the 3 % minimum -> no rate yet
    CHECK(r.remainingHours < 0, "rate needs 3%% of drop, got %.2f h", r.remainingHours);

    auto empty = analytics::Analyze({}, kStart);
    CHECK(empty.percent == -1 && empty.remainingHours < 0, "empty history");
}

static void TestGapsAreNotActiveTime()
{
    // 50% -> 40% over 2 h, PC off for 10 h (device drained to 20% while away), then 20% -> 10% over 2 h.
    std::vector<Sample> h;
    int64_t t = kStart;
    for (int i = 0; i <= 24; ++i) h.push_back({t + i * 300, 50 - (i * 10) / 24, false, true, false});
    t = h.back().t + 10 * 3600;
    for (int i = 0; i <= 24; ++i) h.push_back({t + i * 300, 20 - (i * 10) / 24, false, true, false});
    auto r = analytics::Analyze(h, h.back().t);
    CHECK(Near(r.drainPerHour, 5, 0.1), "gap rate %.2f, want 5 (gap excluded)", r.drainPerHour);
}

static void TestUnseenCharge()
{
    // Discharges, disappears, comes back at 100% without a charging sample: two separate discharges.
    std::vector<Sample> h;
    int64_t t = kStart;
    for (int i = 0; i <= 60; ++i) h.push_back({t + i * 300, 60 - i / 3, false, true, false});
    t = h.back().t + 3600 * 20;
    for (int i = 0; i <= 12; ++i) h.push_back({t + i * 300, 100 - i / 3, false, true, false});
    auto r = analytics::Analyze(h, h.back().t);
    CHECK(Near(r.drainPerHour, 4, 0.1), "rate %.2f, want 4", r.drainPerHour);
    CHECK(Near(r.cycles, 0.24, 0.1), "cycles %.2f, want 0.24 (rise not counted)", r.cycles);
}

static void TestJsonFormats()
{
    std::vector<DeviceReading> d;
    // `--json` array
    bool ok = source::ParseDevicesJson(
        R"([{"key":"xenta:FA60","name":"Attack Shark X6 \/ R1","via":"2.4 GHz receiver","kind":"mouse","percent":50,)"
        R"("level":"","detail":"","charging":false,"asleep":false,"connected":true,"millivolts":0,"graceSec":0},)"
        R"({"key":"bt:{EB}","name":"JBL TUNE500BT","via":"Bluetooth","kind":"headset","percent":30,"charging":true,)"
        R"("asleep":false,"connected":false}])",
        d);
    CHECK(ok && d.size() == 2, "array parse ok=%d n=%zu", ok, d.size());
    if (d.size() == 2)
    {
        CHECK(d[0].name == "Attack Shark X6 / R1" && d[0].percent == 50 && d[0].kind == "mouse", "fields 0");
        CHECK(d[1].charging && !d[1].connected && d[1].percent == 30, "fields 1");
    }
    // status.json document
    ok = source::ParseDevicesJson(
        "\xEF\xBB\xBF{\"version\":1,\"updated\":\"x\",\"source\":\"snapshot\",\"devices\":[{\"key\":\"k\",\"name\":"
        "\"Redmi Buds \\u00e7\",\"kind\":\"headset\",\"via\":\"Bluetooth\",\"percent\":80,\"live\":true,"
        "\"charging\":false,\"asleep\":false,\"connected\":true,\"levelText\":\"\"}]}",
        d);
    CHECK(ok && d.size() == 1 && d[0].percent == 80 && d[0].name == "Redmi Buds \xC3\xA7", "snapshot parse");
    CHECK(!source::ParseDevicesJson("[{\"key\":1,", d), "malformed must fail");
    CHECK(source::ParseDevicesJson("[]", d) && d.empty(), "empty list");
}

// A device missing from complete polls is asleep first, disconnected after the grace period; partial
// polls never change it; it survives a restart.
static void TestHistoryAsleepGrace()
{
    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    std::wstring dir = std::wstring(tmp) + L"phevy_test_history";
    // start from an empty folder
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE)
    {
        do DeleteFileW((dir + L"\\" + fd.cFileName).c_str());
        while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    CreateDirectoryW(dir.c_str(), nullptr);

    const int64_t t0 = kStart;
    DeviceReading mouse{"m", "Mouse", "mouse", "2.4 GHz"};
    mouse.percent = 50;
    {
        history::Store st(dir);
        st.Load(t0);
        st.Record({mouse}, t0, true);
        st.Record({}, t0 + 300, false); // partial poll without it: nothing changes
        auto &d = st.Devices()["m"];
        CHECK(d.samples.size() == 1 && d.info.connected && !d.info.asleep, "partial poll changed the device");
        bool confirm = st.Record({}, t0 + 600, true); // complete poll without it: not believed yet
        CHECK(confirm && d.info.connected && !d.info.asleep, "first miss must ask for confirmation, not dim");
        st.Record({}, t0 + 630, true); // missing again: asleep
        CHECK(d.info.connected && d.info.asleep, "missing device should be asleep");
        CHECK(d.samples.back().asleep && d.samples.back().connected, "asleep sample expected");
        st.Record({}, t0 + history::kAsleepGraceSec - 60, true);
        CHECK(d.info.connected, "still within the grace period");
        st.Record({}, t0 + history::kAsleepGraceSec + 60, true); // grace over: disconnected
        CHECK(!d.info.connected && !d.samples.back().connected, "should be disconnected after the grace");
        st.Record({mouse}, t0 + 4000, true); // back
        CHECK(d.info.connected && !d.info.asleep && d.samples.back().connected, "should be back");
    }
    {
        // After a restart: lastSeen comes from the samples, so the grace still applies.
        history::Store st(dir);
        st.Load(t0 + 4100);
        auto &d = st.Devices()["m"];
        CHECK(d.lastSeen == t0 + 4000, "lastSeen after reload: %lld", (long long)(d.lastSeen - t0));
        st.Record({}, t0 + 4300, true);
        CHECK(d.info.connected && d.info.asleep, "asleep after reload, not disconnected");
        st.Reconnect("m", t0 + 4400); // woke up (mouse input)
        CHECK(d.info.connected && !d.info.asleep && !d.samples.back().asleep, "a woken device is awake at once");
    }
}

// A Bluetooth headset missing from complete polls (Bluetooth turned off) is disconnected, never dimmed
// as asleep.
static void TestBluetoothHeadsetGone()
{
    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    std::wstring dir = std::wstring(tmp) + L"phevy_test_btgone";
    CreateDirectoryW(dir.c_str(), nullptr);
    DeleteFileW((dir + L"\\devices.tsv").c_str());
    history::Store st(dir);
    st.Load(kStart);
    const int64_t t0 = kStart + 1000000 + (GetTickCount64() % 1000) * 1000; // fresh times: old files do not matter
    DeviceReading pods{"bt:{TEST}", "AirPods", "headset", "Bluetooth"};
    pods.percent = 70;
    st.Record({pods}, t0, true);
    auto &d = st.Devices()["bt:{TEST}"];
    bool confirm = st.Record({}, t0 + 300, true);
    CHECK(confirm && d.info.connected, "first miss must ask for confirmation");
    st.Record({}, t0 + 330, true);
    CHECK(!d.info.connected && !d.info.asleep, "a missing Bluetooth headset is disconnected, not asleep");
    CHECK(!d.samples.back().connected, "disconnected sample expected");
    // The fast Bluetooth check needs no confirmation.
    st.Record({pods}, t0 + 400, true);
    st.Disconnect("bt:{TEST}", t0 + 401);
    CHECK(!d.info.connected && !d.samples.back().connected, "Disconnect applies at once");
    st.Reconnect("bt:{TEST}", t0 + 402);
    CHECK(d.info.connected && d.samples.back().connected && d.samples.back().percent == 70, "Reconnect keeps the level");
}

// The engine sometimes cannot read a device in use (busy PC) and reports it "asleep, -1%": one such
// reading must not dim it; a second one in a row may.
static void TestDoubtfulReading()
{
    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    std::wstring dir = std::wstring(tmp) + L"phevy_test_doubt";
    CreateDirectoryW(dir.c_str(), nullptr);
    DeleteFileW((dir + L"\\devices.tsv").c_str());
    history::Store st(dir);
    st.Load(kStart);
    const int64_t t0 = kStart + 1000000 + (GetTickCount64() % 1000) * 1000; // fresh times: old files do not matter
    DeviceReading ok{"doubt-mouse", "Mouse", "mouse", "2.4 GHz"};
    ok.percent = 50;
    DeviceReading unread = ok;
    unread.percent = -1;
    unread.asleep = true;
    st.Record({ok}, t0, true);
    auto &d = st.Devices()["doubt-mouse"];
    bool confirm = st.Record({unread}, t0 + 300, true);
    CHECK(confirm && !d.info.asleep && d.info.percent == 50, "one unreadable poll must not dim the device");
    confirm = st.Record({ok}, t0 + 330, true); // confirmation poll reads it fine
    CHECK(!confirm && !d.info.asleep, "a good reading clears the doubt");
    st.Record({unread}, t0 + 600, true);
    st.Record({unread}, t0 + 630, true); // twice in a row: believed
    CHECK(d.info.asleep, "two unreadable polls in a row: asleep");
    // partial polls (snapshot) are never doubted
    DeviceReading awake = ok;
    st.Record({awake}, t0 + 700, false);
    CHECK(!d.info.asleep, "snapshot reading applies directly");
}

// Right after a restart nothing is known to be connected yet: an unreadable first engine reading of a device
// that was awake before the restart must still be doubted, not shown as asleep.
static void TestDoubtAfterRestart()
{
    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    std::wstring dir = std::wstring(tmp) + L"phevy_test_restart";
    CreateDirectoryW(dir.c_str(), nullptr);
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE)
    {
        do DeleteFileW((dir + L"\\" + fd.cFileName).c_str());
        while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    const int64_t t0 = kStart + 5000000;
    DeviceReading ok{"restart-mouse", "Mouse", "mouse", "2.4 GHz receiver"};
    ok.percent = 40;
    {
        history::Store st(dir);
        st.Load(t0);
        st.Record({ok}, t0, true);
    }
    history::Store st(dir); // restart 10 minutes later
    st.Load(t0 + 600);
    DeviceReading unread = ok;
    unread.percent = -1;
    unread.asleep = true;
    bool confirm = st.Record({unread}, t0 + 610, true);
    auto &d = st.Devices()["restart-mouse"];
    CHECK(confirm && !d.info.asleep, "first unreadable reading after a restart must be confirmed, not dim the device");
}

// ---- usage habits and confidence -------------------------------------------------------------------

static std::vector<std::vector<std::pair<double, double>>> OfficeWeek()
{
    // Monday..Sunday: office days with a lunch break, a short Wednesday, a bit of Saturday, no Sunday.
    std::vector<std::pair<double, double>> day = {{9, 12}, {13, 18}};
    return {day, day, {{9, 12}}, day, day, {{14, 17}}, {}};
}

static void TestHabitProjection()
{
    Sim c;
    c.days = 35;
    c.week = {{{9, 17}}, {{9, 17}}, {{9, 17}}, {{9, 17}}, {{9, 17}}, {}, {}};
    sim::Output o = sim::Run(c);
    // Monday 2026-02-02 08:00 (UTC, used as local time).
    const int64_t monday8 = kStart + 32 * 86400 + 8 * 3600;
    std::vector<Sample> part;
    for (const Sample &x : o.samples)
        if (x.t <= monday8) part.push_back(x);
    analytics::Profile p = analytics::UsageProfile(part, monday8, 0);
    CHECK(p.ok, "profile should be learned after 4 weeks");
    CHECK(p.week[0 * 24 + 10] > 0.85 && p.week[5 * 24 + 10] < 0.05 && p.week[0 * 24 + 20] < 0.05,
          "Mon 10:00 %.2f (in use), Sat 10:00 %.2f and Mon 20:00 %.2f (not)", p.week[10], p.week[130], p.week[20]);
    // 10 hours of use left at Monday 08:00: Monday 09-17 (8 h) and Tuesday 09-11 -> Tuesday ~11:00.
    int64_t at = analytics::ProjectEmpty(p, monday8, 0, 10);
    double hoursAfterTue11 = (at - (monday8 + 27 * 3600)) / 3600.0;
    CHECK(std::fabs(hoursAfterTue11) < 1, "runs out %.2f h away from Tuesday 11:00", hoursAfterTue11);
    // Time zones: the same history seen from UTC+3 moves the profile by three hours.
    analytics::Profile p3 = analytics::UsageProfile(part, monday8, 3 * 3600);
    CHECK(p3.week[0 * 24 + 13] > 0.85 && p3.week[0 * 24 + 10] < 0.05, "UTC+3: 13:00 %.2f, 10:00 %.2f", p3.week[13],
          p3.week[10]);
}

struct Backtest
{
    double medErrNew = 0, medErrOld = 0, coverage = 0, medWidth = 0;
    int points = 0;
};

// Asks "what would we have predicted?" every 3 hours of the second half of a simulated history and
// compares with when the device really ran out.
static Backtest RunBacktest(int step, double jitter, unsigned seed)
{
    Sim c;
    c.days = 70;
    c.week = OfficeWeek();
    c.jitter = jitter;
    c.seed = seed;
    c.step = step;
    c.hoursPerCharge = c.hoursPerChargeEnd = 25;
    c.chargeAt = 0; // "empty" = really empty, which is what the prediction is about
    sim::Output o = sim::Run(c);
    std::vector<double> errNew, errOld, widths;
    int covered = 0;
    for (int64_t now = kStart + 35 * 86400; now < o.end - 10 * 86400; now += 3 * 3600)
    {
        size_t n = 0;
        while (n < o.samples.size() && o.samples[n].t <= now) ++n;
        if (n == 0) continue;
        const Sample &last = o.samples[n - 1];
        if (last.charging || last.percent < 20 || last.percent > 95) continue;
        int64_t truth = -1;
        for (size_t i = n; i < o.samples.size(); ++i)
            if (o.samples[i].charging) { truth = o.samples[i].t; break; }
        if (truth < 0) continue;
        std::vector<Sample> part(o.samples.begin(), o.samples.begin() + n);
        analytics::Insight in = analytics::Analyze(part, now, 0);
        if (in.emptyAt < 0 || in.remainingDays < 0) continue;
        errNew.push_back(std::fabs(in.emptyAt - truth) / 3600.0);
        errOld.push_back(std::fabs(now + in.remainingDays * 86400 - truth) / 3600.0);
        if (in.emptyAtLo > 0 && in.emptyAtHi > 0)
        {
            if (truth >= in.emptyAtLo && truth <= in.emptyAtHi) ++covered;
            widths.push_back((in.emptyAtHi - in.emptyAtLo) / 3600.0);
        }
    }
    auto median = [](std::vector<double> v) {
        if (v.empty()) return -1.0;
        std::sort(v.begin(), v.end());
        return v[v.size() / 2];
    };
    Backtest b;
    b.points = (int)errNew.size();
    b.medErrNew = median(errNew);
    b.medErrOld = median(errOld);
    b.coverage = widths.empty() ? 0 : (double)covered / widths.size();
    b.medWidth = median(widths);
    return b;
}

static void TestBacktest()
{
    // Each family runs over several random weeks; one unlucky week says little, the family as a whole does.
    struct Family { int step; double jitter; std::vector<unsigned> seeds; } families[] = {
        {1, 0.3, {1, 2, 3, 4, 5, 6}}, {10, 0.3, {1, 2, 3, 4}}, {1, 0.1, {1, 2, 3, 4}}};
    for (const Family &fam : families)
    {
        double sumOld = 0, sumNew = 0, sumCov = 0;
        int points = 0;
        for (unsigned seed : fam.seeds)
        {
            Backtest b = RunBacktest(fam.step, fam.jitter, seed);
            printf("  backtest step=%d jitter=%.1f seed=%u: %d points, median error old %.1f h -> new %.1f h, "
                   "range covers %.0f%% (median width %.1f h)\n",
                   fam.step, fam.jitter, seed, b.points, b.medErrOld, b.medErrNew, b.coverage * 100, b.medWidth);
            sumOld += b.medErrOld * b.points;
            sumNew += b.medErrNew * b.points;
            sumCov += b.coverage * b.points;
            points += b.points;
        }
        double oldErr = sumOld / points, newErr = sumNew / points, cov = sumCov / points;
        printf("  => step=%d jitter=%.1f: error old %.1f h -> new %.1f h, ~80%% range covers %.0f%%\n", fam.step,
               fam.jitter, oldErr, newErr, cov * 100);
        CHECK(points > 300, "too few backtest points: %d", points);
        CHECK(newErr < oldErr * 0.6, "habits should clearly beat the weekly average: %.1f vs %.1f h", newErr, oldErr);
        CHECK(cov >= 0.7 && cov <= 0.95, "range coverage %.0f%%, want about 80%%", cov * 100);
    }
}

static void TestRangeText()
{
    SetLanguage(Lang::Tr);
    CHECK(FormatHoursRange(4.3, 5.9) == L"4\u20136 sa", "4.3-5.9 h: %ls", FormatHoursRange(4.3, 5.9).c_str());
    CHECK(FormatHoursRange(1.2, 2.4) == L"1\u20132,5 sa", "1.2-2.4 h: %ls", FormatHoursRange(1.2, 2.4).c_str());
    CHECK(FormatHoursRange(5.4, 6.3) == L"5\u20136 sa", "5.4-6.3 h, not widened: %ls", FormatHoursRange(5.4, 6.3).c_str());
    CHECK(FormatHoursRange(0.6, 0.9) == L"35\u201355 dk", "0.6-0.9 h: %ls", FormatHoursRange(0.6, 0.9).c_str());
    CHECK(FormatHoursRange(10, 10.5).rfind(L"\u2248", 0) == 0, "narrow range shows one value: %ls",
          FormatHoursRange(10, 10.5).c_str());
    SetLanguage(Lang::En);
    CHECK(FormatHoursRange(4.3, 5.9) == L"4\u20136 h", "en: %ls", FormatHoursRange(4.3, 5.9).c_str());
    CHECK(FormatHoursRange(1.2, 2.4) == L"1\u20132.5 h", "en decimal: %ls", FormatHoursRange(1.2, 2.4).c_str());
    SetLanguage(Lang::Tr);
}

static void TestUpdate()
{
    CHECK(update::CompareVersions("0.2.0", "0.1.0") > 0 && update::CompareVersions("v0.10.0", "0.9.3") > 0,
          "newer versions compare greater");
    CHECK(update::CompareVersions("v0.1.0", "0.1.0") == 0 && update::CompareVersions("0.1", "0.1.0") == 0,
          "equal versions");
    CHECK(update::CompareVersions("0.1.0", "0.1.1") < 0, "older compares less");

    update::Release r = update::ParseRelease(
        R"({"tag_name":"v0.2.0","html_url":"https://github.com/phevyy/phevy_battery/releases/tag/v0.2.0",)"
        R"("draft":false,"prerelease":false,"assets":[{"name":"notes.txt","browser_download_url":"https://x/n"},)"
        R"({"name":"PhevyBattery-Setup-0.2.0.exe","browser_download_url":"https://github.com/phevyy/phevy_battery/)"
        R"(releases/download/v0.2.0/PhevyBattery-Setup-0.2.0.exe","digest":"sha256:)"
        R"(eaede9d4067b3cb5c061172bced6715ee511cadb8ad54b1244fcaacf3f763be5"}]})");
    CHECK(r.ok && r.version == "0.2.0" && r.assetName == "PhevyBattery-Setup-0.2.0.exe" && r.sha256.size() == 64,
          "release parse: ok=%d version=%s asset=%s", r.ok, r.version.c_str(), r.assetName.c_str());
    CHECK(!update::ParseRelease(R"({"tag_name":"v9.0.0","html_url":"u","draft":true})").ok, "drafts are ignored");
    CHECK(!update::ParseRelease("not json").ok, "garbage is rejected");

    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    std::wstring f = std::wstring(tmp) + L"phevy_sha_test.txt";
    FILE *fp = _wfopen(f.c_str(), L"wb");
    fwrite("abc", 1, 3, fp);
    fclose(fp);
    std::string h = update::FileSha256(f);
    CHECK(h == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", "sha256(abc) = %s", h.c_str());
    DeleteFileW(f.c_str());
}

static void TestJumpFilter()
{
    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    std::wstring dir = std::wstring(tmp) + L"phevy_jump_test";
    history::Store st(dir);
    int64_t t = kStart;
    auto read = [&](int percent, bool charging = false) {
        DeviceReading d{"x:1", "Mouse", "mouse", "2.4 GHz receiver"};
        d.percent = percent;
        d.charging = charging;
        return st.Record({d}, t, true);
    };
    auto shown = [&] { return st.Devices()["x:1"].info.percent; };
    read(10);
    t += 300;
    CHECK(read(1), "a jump asks for a confirming read");
    CHECK(shown() == 10, "shown %d, want 10", shown());
    t += 3;
    read(1);
    CHECK(shown() == 10, "the same read seconds later does not confirm: %d", shown());
    t += 30;
    read(10);
    CHECK(shown() == 10 && st.Devices()["x:1"].heldPercent < 0, "back to normal: %d", shown());
    t += 300;
    read(60);
    t += 30;
    read(60);
    CHECK(shown() == 60, "a second read confirms: %d", shown());
    t += 300;
    read(58);
    CHECK(shown() == 58, "small change shown at once: %d", shown());
    t += 300;
    read(90, true);
    CHECK(shown() == 90, "charging is not filtered: %d", shown());
    t += 2 * history::kAsleepGraceSec;
    read(20);
    CHECK(shown() == 20, "after a long gap not filtered: %d", shown());
    DeleteFileW((dir + L"\\devices.tsv").c_str());
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"\\*.csv").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE)
    {
        do DeleteFileW((dir + L"\\" + fd.cFileName).c_str());
        while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    RemoveDirectoryW(dir.c_str());
}

static void TestReportIds()
{
    CHECK(report::VidPid(L"USB\\VID_046d&PID_C547\\SERIAL123") == "046D:C547", "usb id");
    std::string bt = report::VidPid(L"HID\\{00001812-0000-1000-8000-00805f9b34fb}_Dev_VID&02046d_PID&b023_REV&0007_d0a1b2c3d4e5\\9&0");
    CHECK(bt == "046D:B023", "bluetooth id: %s", bt.c_str());
    CHECK(report::VidPid(L"USB\\ROOT_HUB30\\4&1") == "", "no vendor id");
}

int main()
{
    TestJumpFilter();
    TestReportIds();
    TestUpdate();
    TestRangeText();
    TestHabitProjection();
    TestBacktest();
    TestDoubtAfterRestart();
    TestDoubtfulReading();
    TestHistoryAsleepGrace();
    TestBluetoothHeadsetGone();
    TestSteadyDevice();
    TestCoarseLevels();
    TestWear();
    TestCharging();
    TestLearning();
    TestGapsAreNotActiveTime();
    TestUnseenCharge();
    TestJsonFormats();
    printf("%d passed, %d failed\n", g_passed, g_failed);
    return g_failed ? 1 : 0;
}
