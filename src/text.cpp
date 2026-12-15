#include "text.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cwchar>

std::wstring Widen(const std::string &s)
{
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n);
    return w;
}

std::string Narrow(const std::wstring &w)
{
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}

// ---- language ----

namespace {
Lang g_lang = Lang::Tr;
bool g_percentFirst = true;
}

Lang SystemLanguage()
{
    return PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_TURKISH ? Lang::Tr : Lang::En;
}

void SetLanguage(Lang lang) { g_lang = lang; }
Lang Language() { return g_lang; }

std::wstring tx(const wchar_t *tr, const wchar_t *en) { return g_lang == Lang::Tr ? tr : en; }

// ---- numbers and times ----

std::wstring FormatDecimal(double v, int decimals)
{
    wchar_t buf[32];
    swprintf(buf, 32, L"%.*f", decimals, v);
    std::wstring s = buf;
    if (g_lang == Lang::Tr)
        for (auto &c : s)
            if (c == L'.') c = L',';
    return s;
}

std::wstring ViaText(const std::string &via)
{
    std::wstring w = Widen(via);
    if (g_lang != Lang::Tr) return w;
    const std::pair<const wchar_t *, const wchar_t *> words[] = {
        {L"receiver", L"al\u0131c\u0131"}, {L"cable", L"kablo"}, {L"wired", L"kablolu"}, {L"dock", L"dok"}};
    for (const auto &wd : words)
        for (size_t at; (at = w.find(wd.first)) != std::wstring::npos;) w.replace(at, wcslen(wd.first), wd.second);
    return w;
}

void SetPercentSignFirst(bool first) { g_percentFirst = first; }

std::wstring FormatPercent(int p)
{
    return g_percentFirst ? L"%" + std::to_wstring(p) : std::to_wstring(p) + L"%";
}

std::wstring FormatHours(double h)
{
    if (h < 0) return L"?";
    const wchar_t *H = g_lang == Lang::Tr ? L" sa" : L" h";
    const wchar_t *M = g_lang == Lang::Tr ? L" dk" : L" min";
    long mins = std::lround(h * 60);
    if (mins < 1) return tx(L"1 dk'dan az", L"under 1 min");
    if (mins < 60) return std::to_wstring(mins) + M;
    if (h >= 10) return std::to_wstring(std::lround(h)) + H;
    // Round to 10 minutes above 2 hours: the estimate is not more precise than that.
    if (h >= 2) mins = (mins + 5) / 10 * 10;
    long hh = mins / 60, mm = mins % 60;
    if (mm == 0) return std::to_wstring(hh) + H;
    return std::to_wstring(hh) + H + L" " + std::to_wstring(mm) + M;
}

std::wstring FormatDays(double d)
{
    if (d < 0) return L"?";
    if (d < 1) return FormatHours(d * 24);
    double shown = d < 3 ? std::round(d * 2) / 2 : (double)std::lround(d);
    std::wstring n = d < 3 ? FormatDecimal(shown, std::fmod(shown, 1) != 0 ? 1 : 0) : std::to_wstring(std::lround(d));
    if (g_lang == Lang::Tr) return n + L" g\u00fcn";
    return n + (shown == 1 ? L" day" : L" days");
}

std::wstring FormatHoursRange(double lo, double hi)
{
    if (lo < 0 || hi < 0) return L"?";
    if (hi <= lo * 1.15) return L"\u2248 " + FormatHours((lo + hi) / 2);
    const wchar_t *H = g_lang == Lang::Tr ? L" sa" : L" h";
    const wchar_t *M = g_lang == Lang::Tr ? L" dk" : L" min";
    if (hi < 1) // minutes, to 5 minutes
    {
        long a = std::max(1L, std::lround(lo * 12) * 5), b = std::max(a + 5, std::lround(hi * 12) * 5);
        return std::to_wstring(a) + L"\u2013" + std::to_wstring(b) + M;
    }
    if (lo >= 1)
    {
        // Whole hours from 3 h up, half hours below; rounded to the nearest so the range is not widened.
        double unit = lo >= 3 ? 1 : 0.5;
        double a = std::round(lo / unit) * unit, b = std::round(hi / unit) * unit;
        if (b <= a) return L"\u2248 " + FormatHours((lo + hi) / 2);
        auto num = [&](double v) { return FormatDecimal(v, std::fmod(v, 1) != 0 ? 1 : 0); };
        return num(a) + L"\u2013" + num(b) + H;
    }
    return FormatHours(lo) + L" \u2013 " + FormatHours(hi);
}

int LocalOffsetSec()
{
    TIME_ZONE_INFORMATION tz;
    DWORD id = GetTimeZoneInformation(&tz);
    LONG bias = tz.Bias + (id == TIME_ZONE_ID_DAYLIGHT ? tz.DaylightBias : id == TIME_ZONE_ID_STANDARD ? tz.StandardBias : 0);
    return -bias * 60;
}

namespace {

int64_t FloorDivT(int64_t a, int64_t b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }

struct LocalTime
{
    int64_t day; // days since 1970-01-01 (local)
    int dow;     // 0 = Monday
    int hour, minute, month, mday;
};

LocalTime ToLocal(int64_t t)
{
    LocalTime l;
    int64_t local = t + LocalOffsetSec();
    l.day = FloorDivT(local, 86400);
    l.dow = (int)(((l.day + 3) % 7 + 7) % 7);
    int64_t sec = local - l.day * 86400;
    l.hour = (int)(sec / 3600);
    l.minute = (int)(sec % 3600 / 60);
    // Civil date from a day count (proleptic Gregorian).
    int64_t z = l.day + 719468, era = FloorDivT(z, 146097), doe = z - era * 146097;
    int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365, doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    int64_t mp = (5 * doy + 2) / 153;
    l.mday = (int)(doy - (153 * mp + 2) / 5 + 1);
    l.month = (int)(mp < 10 ? mp + 3 : mp - 9);
    return l;
}

std::wstring Clock(const LocalTime &l)
{
    wchar_t buf[8];
    swprintf(buf, 8, L"%02d:%02d", l.hour, l.minute);
    return buf;
}

std::wstring DayName(const LocalTime &l, const LocalTime &today)
{
    static const wchar_t *trDays[] = {L"Pazartesi", L"Sal\u0131", L"\u00c7ar\u015famba", L"Per\u015fembe", L"Cuma",
                                      L"Cumartesi", L"Pazar"};
    static const wchar_t *enDays[] = {L"Mon", L"Tue", L"Wed", L"Thu", L"Fri", L"Sat", L"Sun"};
    static const wchar_t *trMonths[] = {L"Oca", L"\u015eub", L"Mar", L"Nis", L"May", L"Haz",
                                        L"Tem", L"A\u011fu", L"Eyl", L"Eki", L"Kas", L"Ara"};
    static const wchar_t *enMonths[] = {L"Jan", L"Feb", L"Mar", L"Apr", L"May", L"Jun",
                                        L"Jul", L"Aug", L"Sep", L"Oct", L"Nov", L"Dec"};
    int64_t ahead = l.day - today.day;
    if (ahead == 0) return tx(L"bug\u00fcn", L"today");
    if (ahead == 1) return tx(L"yar\u0131n", L"tomorrow");
    if (ahead > 1 && ahead < 7) return g_lang == Lang::Tr ? trDays[l.dow] : enDays[l.dow];
    std::wstring m = g_lang == Lang::Tr ? trMonths[l.month - 1] : enMonths[l.month - 1];
    return g_lang == Lang::Tr ? std::to_wstring(l.mday) + L" " + m : m + L" " + std::to_wstring(l.mday);
}

int64_t RoundHalfHour(int64_t t) { return FloorDivT(t + 900, 1800) * 1800; }

} // namespace

std::wstring FormatWhen(int64_t t, int64_t now)
{
    LocalTime l = ToLocal(RoundHalfHour(t)), today = ToLocal(now);
    return DayName(l, today) + L" " + Clock(l);
}

std::wstring FormatWhenRange(int64_t lo, int64_t hi, int64_t now)
{
    LocalTime a = ToLocal(RoundHalfHour(lo)), b = ToLocal(RoundHalfHour(hi)), today = ToLocal(now);
    if (a.day == b.day)
    {
        if (a.hour == b.hour && a.minute == b.minute) return DayName(a, today) + L" " + Clock(a);
        return DayName(a, today) + L" " + Clock(a) + L"\u2013" + Clock(b);
    }
    return DayName(a, today) + L" " + Clock(a) + L" \u2013 " + DayName(b, today) + L" " + Clock(b);
}

std::wstring FormatAgo(int64_t s)
{
    if (g_lang == Lang::Tr)
    {
        if (s < 90) return L"az \u00f6nce";
        if (s < 3600) return std::to_wstring(s / 60) + L" dk \u00f6nce";
        if (s < 86400) return std::to_wstring(s / 3600) + L" sa \u00f6nce";
        return std::to_wstring(s / 86400) + L" g\u00fcn \u00f6nce";
    }
    if (s < 90) return L"just now";
    if (s < 3600) return std::to_wstring(s / 60) + L" min ago";
    if (s < 86400) return std::to_wstring(s / 3600) + L" h ago";
    int64_t days = s / 86400;
    return std::to_wstring(days) + (days == 1 ? L" day ago" : L" days ago");
}
