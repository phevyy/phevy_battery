#include "report.h"

#include <windows.h>
#include <cfgmgr32.h>

#include <cstdio>
#include <cwctype>
#include <set>

#include "text.h"

namespace report {

namespace {

// The last four hex digits of the run that follows `tag` ("VID_046D", "VID&02046D").
std::string HexAfter(const std::wstring &id, const wchar_t *tag)
{
    for (size_t at = id.find(tag); at != std::wstring::npos; at = id.find(tag, at + 1))
    {
        size_t a = at + 3; // past "VID" / "PID"
        if (a >= id.size() || (id[a] != L'_' && id[a] != L'&')) continue;
        std::string hex;
        for (++a; a < id.size() && iswxdigit(id[a]); ++a) hex += (char)towupper(id[a]);
        if (hex.size() >= 4) return hex.substr(hex.size() - 4);
    }
    return std::string();
}

// DEVPKEY_Device_BusReportedDeviceDesc: the product name the device itself reports.
const DEVPROPKEY kBusName = {{0x540b947e, 0x8b40, 0x45bc, {0xa8, 0xa2, 0x6a, 0x0b, 0x89, 0x4c, 0xbd, 0xa2}}, 4};

std::wstring BusName(const wchar_t *instanceId)
{
    DEVINST node;
    if (CM_Locate_DevNodeW(&node, (DEVINSTID_W)instanceId, CM_LOCATE_DEVNODE_NORMAL) != CR_SUCCESS) return L"";
    wchar_t buf[256] = L"";
    ULONG size = sizeof buf - sizeof(wchar_t);
    DEVPROPTYPE type;
    if (CM_Get_DevNode_PropertyW(node, &kBusName, &type, (PBYTE)buf, &size, 0) != CR_SUCCESS) return L"";
    return buf;
}

// One line per distinct VID:PID (and name) present under a bus enumerator.
std::set<std::string> Present(const wchar_t *enumerator, bool withNames)
{
    std::set<std::string> out;
    const ULONG flags = CM_GETIDLIST_FILTER_ENUMERATOR | CM_GETIDLIST_FILTER_PRESENT;
    ULONG len = 0;
    if (CM_Get_Device_ID_List_SizeW(&len, enumerator, flags) != CR_SUCCESS || !len) return out;
    std::vector<wchar_t> list(len);
    if (CM_Get_Device_ID_ListW(enumerator, list.data(), len, flags) != CR_SUCCESS) return out;
    for (const wchar_t *id = list.data(); *id; id += wcslen(id) + 1)
    {
        std::string line = VidPid(id);
        if (line.empty()) continue;
        if (withNames)
        {
            std::wstring name = BusName(id);
            if (!name.empty()) line += "  " + Narrow(name);
        }
        out.insert(line);
    }
    return out;
}

std::string WindowsBuild()
{
    wchar_t buf[32] = L"";
    DWORD size = sizeof buf;
    RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", L"CurrentBuildNumber",
                 RRF_RT_REG_SZ, nullptr, buf, &size);
    return Narrow(buf);
}

} // namespace

std::string VidPid(const std::wstring &instanceId)
{
    std::wstring id = instanceId;
    for (auto &c : id) c = (wchar_t)towupper(c);
    std::string v = HexAfter(id, L"VID"), p = HexAfter(id, L"PID");
    return v.empty() || p.empty() ? std::string() : v + ":" + p;
}

bool Write(const std::wstring &path, const std::vector<DeviceReading> &devices, const std::string &version)
{
    std::string out = "\xEF\xBB\xBF"
                      "Phevy Battery - device report\r\n"
                      "Nothing was sent. Please read this file before sharing it.\r\n\r\n"
                      "Missing device (brand and model): \r\n"
                      "How it connects (USB receiver, Bluetooth, cable): \r\n\r\n";
    out += "Phevy Battery " + version + ", Windows build " + WindowsBuild() + "\r\n\r\n";

    out += "Devices the app knows:\r\n";
    for (const DeviceReading &d : devices)
    {
        // Bluetooth keys hold the device's address: left out.
        std::string key = d.key.rfind("bt:", 0) == 0 ? "bt" : d.key;
        out += "  " + d.name + " | " + d.kind + " | " + d.via + " | " + key + " | " + std::to_string(d.percent) +
               "%" + (d.charging ? " charging" : "") + (d.asleep ? " asleep" : "") +
               (d.connected ? "" : " not connected") + "\r\n";
    }
    if (devices.empty()) out += "  (none)\r\n";

    out += "\r\nUSB devices (vendor:product, name):\r\n";
    for (const std::string &l : Present(L"USB", true)) out += "  " + l + "\r\n";
    out += "\r\nHID devices (vendor:product):\r\n";
    for (const std::string &l : Present(L"HID", false)) out += "  " + l + "\r\n";

    FILE *f = _wfopen(path.c_str(), L"wb");
    if (!f) return false;
    bool ok = fwrite(out.data(), 1, out.size(), f) == out.size();
    return fclose(f) == 0 && ok;
}

} // namespace report
