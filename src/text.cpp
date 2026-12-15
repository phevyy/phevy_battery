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
