#pragma once
// UTF-8 <-> UTF-16 and the Turkish wording of durations and times.
#include <cstdint>
#include <string>

std::wstring Widen(const std::string &utf8);
std::string Narrow(const std::wstring &wide);

// "45 dk", "5 sa 20 dk", "38 sa"
std::wstring FormatHours(double hours);
// "2 gün", "1,5 gün", "9 gün"
std::wstring FormatDays(double days);
// "az önce", "12 dk önce", "3 sa önce", "2 gün önce"
std::wstring FormatAgo(int64_t seconds);
// "12,3"
std::wstring FormatDecimal(double v, int decimals);
// "%50" (Turkish, default) or "50%", as chosen in the settings.
std::wstring FormatPercent(int p);
void SetPercentSignFirst(bool first);
