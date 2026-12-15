// Unit tests: analytics on simulated device histories, JSON parsing of both engine formats.
// Build and run: build.bat test
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "../src/analytics.h"
#include "../src/history.h"
#include <windows.h>
#include "../src/simulate.h"
#include "../src/source.h"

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
    }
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

int main()
{
    TestDoubtAfterRestart();
    TestDoubtfulReading();
    TestHistoryAsleepGrace();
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
