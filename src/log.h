#pragma once
// Optional diagnostics log (--log): %LOCALAPPDATA%\PhevyBattery\debug.log, truncated at start.
// Off by default; when off, Log() returns right away.

void LogOpen(const wchar_t *path);
bool LogEnabled();
void Log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
