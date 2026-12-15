#include "text.h"

#include <windows.h>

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

std::wstring FormatDecimal(double v, int decimals)
{
    wchar_t buf[32];
    swprintf(buf, 32, L"%.*f", decimals, v);
    std::wstring s = buf;
    for (auto &c : s)
        if (c == L'.') c = L',';
    return s;
}

namespace {
bool g_percentFirst = true;
}

void SetPercentSignFirst(bool first) { g_percentFirst = first; }

std::wstring FormatPercent(int p)
{
    return g_percentFirst ? L"%" + std::to_wstring(p) : std::to_wstring(p) + L"%";
}

std::wstring FormatHours(double h)
{
    if (h < 0) return L"?";
    long mins = std::lround(h * 60);
    if (mins < 1) return L"1 dk'dan az";
    if (mins < 60) return std::to_wstring(mins) + L" dk";
    if (h >= 10) return std::to_wstring(std::lround(h)) + L" sa";
    // Round to 10 minutes above 2 hours: the estimate is not more precise than that.
    if (h >= 2) mins = (mins + 5) / 10 * 10;
    long hh = mins / 60, mm = mins % 60;
    if (mm == 0) return std::to_wstring(hh) + L" sa";
    return std::to_wstring(hh) + L" sa " + std::to_wstring(mm) + L" dk";
}

std::wstring FormatDays(double d)
{
    if (d < 0) return L"?";
    if (d < 1) return FormatHours(d * 24);
    if (d < 3) return FormatDecimal(std::round(d * 2) / 2, std::fmod(std::round(d * 2), 2) ? 1 : 0) + L" gün";
    return std::to_wstring(std::lround(d)) + L" gün";
}

std::wstring FormatAgo(int64_t s)
{
    if (s < 90) return L"az önce";
    if (s < 3600) return std::to_wstring(s / 60) + L" dk önce";
    if (s < 86400) return std::to_wstring(s / 3600) + L" sa önce";
    return std::to_wstring(s / 86400) + L" gün önce";
}
