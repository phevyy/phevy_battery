#include "bluetooth.h"

#include <initguid.h>
#include <windows.h>
#include <cfgmgr32.h>
#include <devpkey.h>

#include <map>
#include <string>

#include "log.h"
#include "text.h"

namespace bluetooth {

namespace {

// Battery level (0-100) Windows got from the headset over the Hands-Free Profile.
const DEVPROPKEY kHfpBattery = {{0x104EA319, 0x6EE2, 0x4701, {0xBD, 0x47, 0x8D, 0xDB, 0xF4, 0x25, 0xBB, 0xE5}}, 2};
// Whether the Bluetooth device is connected right now (on the device's main node).
const DEVPROPKEY kConnected = {{0x83DA6326, 0x97A6, 0x4088, {0x94, 0x53, 0xA1, 0x92, 0x3F, 0x57, 0x3B, 0x29}}, 15};

bool StartsWith(const std::wstring &s, const wchar_t *prefix)
{
    size_t n = wcslen(prefix);
    return s.size() >= n && _wcsnicmp(s.c_str(), prefix, n) == 0;
}

// Reads a property into `buf`; returns its type, or DEVPROP_TYPE_EMPTY when missing.
DEVPROPTYPE Prop(DEVINST dn, const DEVPROPKEY &key, std::vector<BYTE> &buf)
{
    DEVPROPTYPE type = DEVPROP_TYPE_EMPTY;
    ULONG size = 0;
    CONFIGRET cr = CM_Get_DevNode_PropertyW(dn, &key, &type, nullptr, &size, 0);
    if (cr != CR_BUFFER_SMALL || size == 0) return DEVPROP_TYPE_EMPTY;
    buf.resize(size);
    if (CM_Get_DevNode_PropertyW(dn, &key, &type, buf.data(), &size, 0) != CR_SUCCESS) return DEVPROP_TYPE_EMPTY;
    return type;
}

std::string ContainerKey(DEVINST dn)
{
    std::vector<BYTE> buf;
    if (Prop(dn, DEVPKEY_Device_ContainerId, buf) != DEVPROP_TYPE_GUID || buf.size() < sizeof(GUID)) return {};
    wchar_t text[40];
    if (!StringFromGUID2(*(GUID *)buf.data(), text, 40)) return {};
    return "bt:" + Narrow(text); // "bt:{3DC22EF4-...}", upper case like the engine's keys
}

struct Partial
{
    std::string name;
    int battery = -1;
    bool haveMain = false, connected = false;
};

} // namespace

std::vector<DeviceReading> Read()
{
    std::vector<DeviceReading> out;
    ULONG len = 0;
    const ULONG flags = CM_GETIDLIST_FILTER_ENUMERATOR | CM_GETIDLIST_FILTER_PRESENT;
    if (CM_Get_Device_ID_List_SizeW(&len, L"BTHENUM", flags) != CR_SUCCESS || len < 2) return out;
    std::wstring ids(len, L'\0');
    if (CM_Get_Device_ID_ListW(L"BTHENUM", &ids[0], len, flags) != CR_SUCCESS) return out;

    std::map<std::string, Partial> byContainer;
    std::vector<BYTE> buf;
    for (const wchar_t *id = ids.c_str(); *id; id += wcslen(id) + 1)
    {
        std::wstring instance = id;
        bool main = StartsWith(instance, L"BTHENUM\\DEV_");
        bool handsFree = StartsWith(instance, L"BTHENUM\\{0000111E-");
        if (!main && !handsFree) continue;
        DEVINST dn;
        if (CM_Locate_DevNodeW(&dn, &instance[0], CM_LOCATE_DEVNODE_NORMAL) != CR_SUCCESS) continue;
        std::string key = ContainerKey(dn);
        if (key.empty()) continue;
        Partial &p = byContainer[key];
        if (handsFree)
        {
            if (Prop(dn, kHfpBattery, buf) == DEVPROP_TYPE_BYTE && !buf.empty() && buf[0] <= 100) p.battery = buf[0];
        }
        else
        {
            p.haveMain = true;
            if (Prop(dn, kConnected, buf) == DEVPROP_TYPE_BOOLEAN && !buf.empty())
                p.connected = *(DEVPROP_BOOLEAN *)buf.data() != DEVPROP_FALSE;
            if (Prop(dn, DEVPKEY_Device_FriendlyName, buf) == DEVPROP_TYPE_STRING)
                p.name = Narrow((const wchar_t *)buf.data());
        }
    }

    for (auto &kv : byContainer)
    {
        const Partial &p = kv.second;
        if (!p.haveMain || p.battery < 0) continue; // not a headset with a Hands-Free battery level
        DeviceReading d;
        d.key = kv.first;
        d.name = p.name.empty() ? "Bluetooth" : p.name;
        d.kind = "headset";
        d.via = "Bluetooth";
        d.percent = p.battery; // the last value Windows got; while disconnected it is the last known one
        d.connected = p.connected;
        Log("bluetooth: %s '%s' %d%% connected=%d", d.key.c_str(), d.name.c_str(), d.percent, (int)d.connected);
        out.push_back(std::move(d));
    }
    return out;
}

} // namespace bluetooth
