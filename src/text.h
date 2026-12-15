#pragma once
// UTF-8 <-> UTF-16, the interface language, and the wording of durations, times and numbers.
#include <cstdint>
#include <string>

// Interface language: Turkish or English. Every user-facing text goes through tx().
enum class Lang { Tr, En };
Lang SystemLanguage(); // Turkish when Windows' display language is Turkish, English otherwise
void SetLanguage(Lang lang);
Lang Language();
std::wstring tx(const wchar_t *tr, const wchar_t *en); // the text in the current language

std::wstring Widen(const std::string &utf8);
std::string Narrow(const std::wstring &wide);

// "45 dk" / "45 min", "5 sa 20 dk" / "5 h 20 min"
std::wstring FormatHours(double hours);
// "4–6 sa" / "4–6 h", "40–55 dk", "45 dk – 1,5 sa"; "≈ 5 sa" when the range is narrow.
std::wstring FormatHoursRange(double lo, double hi);
// A moment, in local time, as people say it: "bugün 18:30" / "today 18:30", "yarın 09:00", "Perşembe 15:00"
// / "Thu 15:00", "21 Ara 15:00" (rounded to half an hour).
std::wstring FormatWhen(int64_t t, int64_t now);
// "Perşembe 13:00–17:00", or "Çarşamba 16:00 – Perşembe 11:00" across days.
std::wstring FormatWhenRange(int64_t lo, int64_t hi, int64_t now);
int LocalOffsetSec(); // local time minus UTC, now
// "1,5 gün" / "1.5 days"
std::wstring FormatDays(double days);
// "az önce" / "just now", "12 dk önce" / "12 min ago"
std::wstring FormatAgo(int64_t seconds);
// "12,3" (Turkish) / "12.3"
std::wstring FormatDecimal(double v, int decimals);
// How a device is connected, in the interface language ("2.4 GHz receiver" -> "2.4 GHz alıcı").
std::wstring ViaText(const std::string &via);
// "%50" or "50%", as chosen in the settings.
std::wstring FormatPercent(int p);
void SetPercentSignFirst(bool first);
