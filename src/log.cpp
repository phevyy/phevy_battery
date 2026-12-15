#include "log.h"

#include <windows.h>

#include <cstdarg>
#include <cstdio>

namespace {
FILE *g_log = nullptr;
}

void LogOpen(const wchar_t *path)
{
    if (g_log) fclose(g_log);
    g_log = _wfopen(path, L"w");
}

bool LogEnabled() { return g_log != nullptr; }

void Log(const char *fmt, ...)
{
    if (!g_log) return;
    SYSTEMTIME st;
    GetLocalTime(&st);
    fprintf(g_log, "%02d:%02d:%02d.%03d ", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
    va_list ap;
    va_start(ap, fmt);
    vfprintf(g_log, fmt, ap);
    va_end(ap);
    fputc('\n', g_log);
    fflush(g_log);
}
