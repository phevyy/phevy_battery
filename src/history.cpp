#include "history.h"

#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>

#include "log.h"
#include "text.h"

namespace history {

namespace {

// Field separator in devices.tsv; names never contain tabs or newlines after Clean().
std::string Clean(std::string s)
{
    for (auto &c : s)
        if (c == '\t' || c == '\n' || c == '\r') c = ' ';
    return s;
}

std::vector<std::string> Split(const std::string &line, char sep)
{
    std::vector<std::string> out;
    size_t a = 0;
    for (;;)
    {
        size_t b = line.find(sep, a);
        out.push_back(line.substr(a, b == std::string::npos ? std::string::npos : b - a));
        if (b == std::string::npos) break;
        a = b + 1;
    }
    return out;
}

bool ReadAll(const std::wstring &path, std::string &out)
{
    FILE *f = _wfopen(path.c_str(), L"rb");
    if (!f) return false;
    char buf[16384];
    size_t n;
    out.clear();
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) out.append(buf, n);
    fclose(f);
    return true;
}

bool WriteAll(const std::wstring &path, const std::string &data)
{
    std::wstring tmp = path + L".tmp";
    FILE *f = _wfopen(tmp.c_str(), L"wb");
    if (!f) return false;
    bool ok = fwrite(data.data(), 1, data.size(), f) == data.size();
    ok = fclose(f) == 0 && ok;
    return ok && MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING);
}

std::string FormatSample(const Sample &s)
{
    char buf[64];
    int flags = (s.charging ? 1 : 0) | (s.connected ? 2 : 0) | (s.asleep ? 4 : 0);
    snprintf(buf, sizeof buf, "%lld,%d,%d\n", (long long)s.t, s.percent, flags);
    return buf;
}

} // namespace

std::wstring Store::FileFor(const std::string &key) const
{
    // FNV-1a of the key: device keys contain characters that are not allowed in file names.
    uint64_t h = 1469598103934665603ull;
    for (unsigned char c : key) h = (h ^ c) * 1099511628211ull;
    wchar_t name[40];
    swprintf(name, 40, L"\\h_%016llx.csv", (unsigned long long)h);
    return dir_ + name;
}

void Store::Load(int64_t now)
{
    CreateDirectoryW(dir_.c_str(), nullptr);
    std::string index;
    if (!ReadAll(dir_ + L"\\devices.tsv", index)) return;
    for (const std::string &line : Split(index, '\n'))
    {
        auto f = Split(line, '\t');
        if (f.size() < 5 || f[0].empty()) continue;
        Device d;
        d.info.key = f[0];
        d.info.name = f[1];
        d.info.kind = f[2];
        d.info.via = f[3];
        d.lastSeen = _atoi64(f[4].c_str());
        d.info.connected = false;

        std::string data;
        std::wstring file = FileFor(d.info.key);
        if (ReadAll(file, data))
        {
            bool stale = false;
            for (const std::string &l : Split(data, '\n'))
            {
                auto v = Split(l, ',');
                if (v.size() < 3) continue;
                Sample s;
                s.t = _atoi64(v[0].c_str());
                s.percent = atoi(v[1].c_str());
                int flags = atoi(v[2].c_str());
                s.charging = flags & 1;
                s.connected = flags & 2;
                s.asleep = flags & 4;
                if (s.t < now - kKeepDays * 86400) { stale = true; continue; }
                if (!d.samples.empty() && s.t < d.samples.back().t) continue; // clock went back
                d.samples.push_back(s);
            }
            if (stale) // compact: rewrite without the expired samples
            {
                std::string out;
                for (const Sample &s : d.samples) out += FormatSample(s);
                WriteAll(file, out);
            }
            int64_t memFrom = now - kMemoryDays * 86400;
            auto it = std::find_if(d.samples.begin(), d.samples.end(), [&](const Sample &s) { return s.t >= memFrom; });
            d.samples.erase(d.samples.begin(), it);
        }
        if (!d.samples.empty())
        {
            d.info.percent = d.samples.back().percent;
            d.info.charging = d.samples.back().charging;
        }
        // The index is rewritten rarely: the last awake reading is the better "last seen".
        for (auto it = d.samples.rbegin(); it != d.samples.rend(); ++it)
            if (it->connected && !it->asleep)
            {
                d.lastSeen = std::max(d.lastSeen, it->t);
                break;
            }
        devices_[d.info.key] = std::move(d);
    }
}

void Store::Append(Device &d, const Sample &s, bool force)
{
    if (!d.samples.empty())
    {
        if (s.t <= d.samples.back().t) return;
        if (!force && !ShouldAppend(d.samples.back(), s)) return;
    }
    d.samples.push_back(s);
    if (readOnly_) return;
    FILE *f = _wfopen(FileFor(d.info.key).c_str(), L"ab");
    if (!f) return;
    std::string line = FormatSample(s);
    fwrite(line.data(), 1, line.size(), f);
    fclose(f);
}

bool Store::Record(const std::vector<DeviceReading> &devs, int64_t now, bool complete)
{
    bool indexChanged = false;
    bool wantConfirm = false;
    std::map<std::string, bool> present;
    for (const DeviceReading &r : devs)
    {
        present[r.key] = true;
        auto it = devices_.find(r.key);
        if (it == devices_.end())
        {
            it = devices_.emplace(r.key, Device()).first;
            indexChanged = true;
        }
        Device &d = it->second;
        // Awake a moment ago, asleep or unreadable now: wait for a second opinion before showing it.
        bool doubtful = complete && r.connected && (r.asleep || r.percent < 0) && r.levelText.empty();
        // Awake now, or (right after a restart, before any poll) awake in its last sample of the last 30 minutes.
        bool lastAwake = !d.samples.empty() && d.samples.back().connected && !d.samples.back().asleep &&
                         now - d.samples.back().t <= kAsleepGraceSec;
        bool wasAwake = (d.info.connected && !d.info.asleep && !d.samples.empty()) || (!d.info.connected && lastAwake);
        if (doubtful && wasAwake && !d.doubt)
        {
            Log("history: %s reads as asleep/unreadable once -> confirm before showing", r.key.c_str());
            d.doubt = true;
            wantConfirm = true;
            continue;
        }
        d.doubt = false;
        const Sample *last = d.samples.empty() ? nullptr : &d.samples.back();
        bool jump = last && r.connected && !r.asleep && !r.charging && !last->charging && r.percent >= 0 &&
                    last->percent >= 0 && std::abs(r.percent - last->percent) >= kJumpPct &&
                    now - d.lastSeen <= kAsleepGraceSec;
        bool confirmed = d.heldPercent >= 0 && std::abs(r.percent - d.heldPercent) < kJumpPct &&
                         now - d.heldAt >= kConfirmAfterSec;
        if (jump && !confirmed)
        {
            if (d.heldPercent < 0 || std::abs(r.percent - d.heldPercent) >= kJumpPct)
            {
                Log("history: %s jumps %d%% -> %d%%: confirm before showing", r.key.c_str(), last->percent, r.percent);
                d.heldPercent = r.percent;
                d.heldAt = now;
            }
            wantConfirm = true;
            continue; // keep showing the last level
        }
        d.heldPercent = -1;
        if (d.info.name != r.name || d.info.kind != r.kind || d.info.via != r.via) indexChanged = true;
        if (now - d.lastSeen > 6 * 3600) indexChanged = true; // keep lastSeen in the index roughly current
        d.info = r;
        d.lastSeen = now;
        if (r.percent < 0 && r.levelText.empty() && r.connected) continue; // nothing to record
        Sample s;
        s.t = now;
        s.percent = r.percent;
        s.charging = r.charging;
        s.connected = r.connected;
        s.asleep = r.asleep;
        Append(d, s, false);
    }
    for (auto &kv : devices_)
    {
        Device &d = kv.second;
        if (!complete || present.count(kv.first)) continue;
        if (d.samples.empty() || !d.samples.back().connected)
        {
            d.info.connected = false;
            continue;
        }
        if (d.info.connected && !d.info.asleep && !d.doubt)
        {
            Log("history: %s missing once -> confirm before showing", kv.first.c_str());
            d.doubt = true;
            wantConfirm = true;
            continue;
        }
        d.doubt = false;
        Sample s = d.samples.back();
        s.t = now;
        s.charging = false;
        // A Bluetooth headset that drops out of the list is gone (Bluetooth off), not asleep: a sleeping one
        // stays listed by Windows as not connected.
        const bool btHeadset = d.info.kind == "headset" && kv.first.rfind("bt:", 0) == 0;
        if (!btHeadset && now - d.lastSeen <= kAsleepGraceSec)
        {
            // Probably asleep: keep the last level on screen (dimmed), but not as active time.
            Log("history: %s missing from a complete poll -> asleep (last seen %llds ago)", kv.first.c_str(),
                (long long)(now - d.lastSeen));
            d.info.connected = true; // after a restart it starts out as not connected until a poll says so
            d.info.asleep = true;
            s.asleep = true;
            Append(d, s, false);
        }
        else
        {
            Log("history: %s missing for %llds -> disconnected", kv.first.c_str(), (long long)(now - d.lastSeen));
            d.info.connected = false;
            d.info.asleep = false;
            s.connected = false;
            s.asleep = false;
            Append(d, s, true);
        }
    }
    if (indexChanged) SaveIndex();
    return wantConfirm;
}

void Store::Disconnect(const std::string &key, int64_t now)
{
    auto it = devices_.find(key);
    if (it == devices_.end()) return;
    Device &d = it->second;
    if (!d.info.connected || d.samples.empty()) return;
    d.info.connected = d.info.asleep = d.doubt = false;
    Sample s = d.samples.back();
    s.t = now;
    s.charging = s.connected = s.asleep = false;
    Append(d, s, true);
}

void Store::Reconnect(const std::string &key, int64_t now)
{
    auto it = devices_.find(key);
    if (it == devices_.end()) return;
    Device &d = it->second;
    if ((d.info.connected && !d.info.asleep) || d.samples.empty()) return;
    d.info.connected = true;
    d.info.asleep = d.doubt = false;
    d.lastSeen = now;
    Sample s = d.samples.back();
    s.t = now;
    s.connected = true;
    s.charging = s.asleep = false;
    Append(d, s, true);
}

void Store::MarkAll(int64_t now)
{
    for (auto &kv : devices_)
    {
        Device &d = kv.second;
        if (d.samples.empty() || !d.samples.back().connected) continue;
        Sample s = d.samples.back();
        s.t = now;
        Append(d, s, true);
    }
}

void Store::Inject(const DeviceReading &info, std::vector<Sample> samples)
{
    readOnly_ = true;
    Device d;
    d.info = info;
    d.samples = std::move(samples);
    d.lastSeen = d.samples.empty() ? 0 : d.samples.back().t;
    devices_[info.key] = std::move(d);
}

void Store::SaveIndex()
{
    if (readOnly_) return;
    std::string out;
    for (const auto &kv : devices_)
    {
        const Device &d = kv.second;
        out += Clean(d.info.key) + '\t' + Clean(d.info.name) + '\t' + Clean(d.info.kind) + '\t' + Clean(d.info.via) +
               '\t' + std::to_string((long long)d.lastSeen) + '\n';
    }
    WriteAll(dir_ + L"\\devices.tsv", out);
}

} // namespace history
