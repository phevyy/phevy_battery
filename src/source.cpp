#include "source.h"

#include <windows.h>
#include <tlhelp32.h>

#include "json.h"
#include "text.h"

namespace source {

bool ParseDevicesJson(const std::string &text, std::vector<DeviceReading> &out)
{
    out.clear();
    json::Value doc;
    if (!json::Parse(text, doc)) return false;
    const json::Value *list = &doc;
    if (doc.type == json::Value::Object) list = doc.Get("devices");
    if (!list || list->type != json::Value::Array) return false;
    for (const json::Value &v : list->items)
    {
        if (v.type != json::Value::Object) continue;
        DeviceReading d;
        d.key = v.GetStr("key");
        d.name = v.GetStr("name");
        if (d.key.empty()) d.key = d.name;
        if (d.key.empty()) continue;
        d.kind = v.GetStr("kind");
        d.via = v.GetStr("via");
        d.levelText = v.GetStr("levelText", v.GetStr("level"));
        double p = v.GetNum("percent", -1);
        d.percent = p >= 0 && p <= 100 ? (int)p : -1;
        d.charging = v.GetBool("charging");
        d.asleep = v.GetBool("asleep");
        d.connected = v.GetBool("connected", true);
        out.push_back(std::move(d));
    }
    return true;
}

namespace {

std::wstring LocalAppData()
{
    wchar_t buf[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", buf, MAX_PATH);
    return n && n < MAX_PATH ? std::wstring(buf) : std::wstring();
}

bool ReadFileUtf8(const std::wstring &path, std::string &out)
{
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size;
    bool ok = GetFileSizeEx(f, &size) && size.QuadPart < (4 << 20);
    if (ok)
    {
        out.resize((size_t)size.QuadPart);
        DWORD got = 0;
        ok = out.empty() || (ReadFile(f, &out[0], (DWORD)out.size(), &got, nullptr) && got == out.size());
    }
    CloseHandle(f);
    return ok;
}

// A BatteryHub.exe that we did not start ourselves is running.
bool HubRunning()
{
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return false;
    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof pe;
    bool found = false;
    DWORD self = GetCurrentProcessId();
    for (BOOL more = Process32FirstW(snap, &pe); more && !found; more = Process32NextW(snap, &pe))
        found = lstrcmpiW(pe.szExeFile, L"BatteryHub.exe") == 0 && pe.th32ParentProcessID != self;
    CloseHandle(snap);
    return found;
}

bool TrySnapshot(Result &r)
{
    std::wstring dir = LocalAppData();
    if (dir.empty() || !HubRunning()) return false;
    std::string text;
    if (!ReadFileUtf8(dir + L"\\WirelessBattery\\status.json", text)) return false;
    if (!ParseDevicesJson(text, r.devices)) return false;
    r.ok = true;
    r.kind = Kind::HubSnapshot;
    return true;
}

void RunEngineInto(const std::wstring &exe, unsigned timeoutMs, Result &r)
{
    if (GetFileAttributesW(exe.c_str()) == INVALID_FILE_ATTRIBUTES)
    {
        r.error = tx(L"Motor bulunamadı: engine\\BatteryHub.exe", L"Engine not found: engine\\BatteryHub.exe");
        return;
    }
    SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
    HANDLE rd = nullptr, wr = nullptr;
    // A big pipe buffer so the child never blocks on a full pipe while we wait for it to exit.
    if (!CreatePipe(&rd, &wr, &sa, 1 << 20))
    {
        r.error = tx(L"Motor başlatılamadı (pipe)", L"Could not start the engine (pipe)");
        return;
    }
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
    HANDLE nul = CreateFileW(L"NUL", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa,
                             OPEN_EXISTING, 0, nullptr);

    STARTUPINFOW si{};
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = nul;
    si.hStdOutput = wr;
    si.hStdError = nul;
    PROCESS_INFORMATION pi{};
    std::wstring cmd = L"\"" + exe + L"\" --json";
    std::wstring dir = exe.substr(0, exe.find_last_of(L"\\/"));
    // Normal priority on purpose: the engine asks each device and waits a short time for the answer. At idle
    // priority on a busy PC it missed answers and reported a mouse in use as asleep. Its CPU use is ~0.1 s per
    // run; the rest of the run is waiting, which costs nothing.
    BOOL started = CreateProcessW(exe.c_str(), &cmd[0], nullptr, nullptr, TRUE,
                                  CREATE_NO_WINDOW | NORMAL_PRIORITY_CLASS, nullptr, dir.c_str(), &si, &pi);
    CloseHandle(wr);
    if (nul != INVALID_HANDLE_VALUE) CloseHandle(nul);
    if (!started)
    {
        CloseHandle(rd);
        r.error = tx(L"Motor başlatılamadı", L"Could not start the engine");
        return;
    }
    CloseHandle(pi.hThread);
    if (WaitForSingleObject(pi.hProcess, timeoutMs) == WAIT_TIMEOUT)
    {
        TerminateProcess(pi.hProcess, 1);
        WaitForSingleObject(pi.hProcess, 2000);
    }
    CloseHandle(pi.hProcess);

    std::string text;
    char buf[4096];
    DWORD got;
    while (ReadFile(rd, buf, sizeof buf, &got, nullptr) && got) text.append(buf, got);
    CloseHandle(rd);

    if (ParseDevicesJson(text, r.devices))
    {
        r.ok = true;
        r.kind = Kind::Engine;
    }
    else r.error = tx(L"Motor yanıtı okunamadı", L"Could not read the engine's answer");
}

} // namespace

Result RunEngine(const std::wstring &engineExe, unsigned timeoutMs)
{
    Result r;
    RunEngineInto(engineExe, timeoutMs, r);
    return r;
}

Result ReadSnapshot()
{
    Result r;
    if (!TrySnapshot(r)) r = Result();
    return r;
}

} // namespace source
