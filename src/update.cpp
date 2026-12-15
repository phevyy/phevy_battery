#include "update.h"

#include <windows.h>
#include <bcrypt.h>
#include <shellapi.h>
#include <winhttp.h>

#include <algorithm>
#include <cstdio>
#include <vector>

#include "json.h"
#include "log.h"
#include "text.h"
#include "version.h"

namespace update {

namespace {

const wchar_t kHost[] = L"api.github.com";
const wchar_t kLatestPath[] = L"/repos/phevyy/phevy_battery/releases/latest";
const wchar_t kAppId[] = L"{8C5B2E7A-4F1D-4B3A-9E62-6A1F0D2C7B45}_is1"; // the installer's AppId

// GET over HTTPS, following redirects. `sink` receives the body in chunks; returns the HTTP status (0 on
// a network error).
template <class Sink> DWORD HttpGet(const std::wstring &host, const std::wstring &path, Sink sink, std::wstring &error)
{
    std::wstring agent = L"PhevyBattery/" + Widen(APP_VERSION_STR);
    HINTERNET s = WinHttpOpen(agent.c_str(), WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME,
                              WINHTTP_NO_PROXY_BYPASS, 0);
    if (!s) s = WinHttpOpen(agent.c_str(), WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME,
                            WINHTTP_NO_PROXY_BYPASS, 0); // Windows before 8.1
    DWORD status = 0;
    HINTERNET c = s ? WinHttpConnect(s, host.c_str(), INTERNET_DEFAULT_HTTPS_PORT, 0) : nullptr;
    HINTERNET r = c ? WinHttpOpenRequest(c, L"GET", path.c_str(), nullptr, WINHTTP_NO_REFERER,
                                         WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE)
                    : nullptr;
    if (r)
    {
        WinHttpSetTimeouts(r, 10000, 10000, 15000, 30000);
        const wchar_t *headers = L"Accept: application/vnd.github+json\r\n";
        if (WinHttpSendRequest(r, headers, (DWORD)-1L, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
            WinHttpReceiveResponse(r, nullptr))
        {
            DWORD size = sizeof status;
            WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
                                &status, &size, WINHTTP_NO_HEADER_INDEX);
            std::vector<char> buf(64 * 1024);
            DWORD got = 0;
            while (WinHttpReadData(r, buf.data(), (DWORD)buf.size(), &got) && got)
                if (!sink(buf.data(), got))
                {
                    status = 0;
                    break;
                }
        }
    }
    if (!status) error = tx(L"Bağlantı kurulamadı", L"Could not connect");
    if (r) WinHttpCloseHandle(r);
    if (c) WinHttpCloseHandle(c);
    if (s) WinHttpCloseHandle(s);
    return status;
}

bool SplitUrl(const std::string &url, std::wstring &host, std::wstring &path)
{
    const std::string prefix = "https://";
    if (url.compare(0, prefix.size(), prefix) != 0) return false;
    size_t slash = url.find('/', prefix.size());
    if (slash == std::string::npos) return false;
    host = Widen(url.substr(prefix.size(), slash - prefix.size()));
    path = Widen(url.substr(slash));
    return true;
}

std::wstring Lower(std::wstring s)
{
    for (auto &c : s) c = (wchar_t)towlower(c);
    return s;
}

} // namespace

int CompareVersions(const std::string &a, const std::string &b)
{
    auto parts = [](std::string v) {
        if (!v.empty() && (v[0] == 'v' || v[0] == 'V')) v.erase(0, 1);
        std::vector<long> p;
        long n = 0;
        bool any = false;
        for (char ch : v)
        {
            if (ch >= '0' && ch <= '9') { n = n * 10 + (ch - '0'); any = true; }
            else if (ch == '.') { p.push_back(n); n = 0; any = false; }
            else break; // "-beta" and the like: ignored
        }
        if (any || !p.empty()) p.push_back(n);
        return p;
    };
    std::vector<long> x = parts(a), y = parts(b);
    for (size_t i = 0; i < std::max(x.size(), y.size()); ++i)
    {
        long u = i < x.size() ? x[i] : 0, w = i < y.size() ? y[i] : 0;
        if (u != w) return u < w ? -1 : 1;
    }
    return 0;
}

Release ParseRelease(const std::string &text)
{
    Release r;
    json::Value doc;
    if (!json::Parse(text, doc) || doc.type != json::Value::Object)
    {
        r.error = tx(L"Sürüm bilgisi okunamadı", L"Could not read the release information");
        return r;
    }
    if (doc.GetBool("draft") || doc.GetBool("prerelease"))
    {
        r.error = L"draft/prerelease";
        return r;
    }
    std::string tag = doc.GetStr("tag_name");
    r.version = !tag.empty() && (tag[0] == 'v' || tag[0] == 'V') ? tag.substr(1) : tag;
    r.pageUrl = doc.GetStr("html_url");
    if (const json::Value *assets = doc.Get("assets"))
        for (const json::Value &a : assets->items)
        {
            std::string name = a.GetStr("name");
            bool installer = name.rfind("PhevyBattery-Setup-", 0) == 0 && name.size() > 4 &&
                             name.compare(name.size() - 4, 4, ".exe") == 0;
            if (!installer) continue;
            r.assetName = name;
            r.assetUrl = a.GetStr("browser_download_url");
            std::string digest = a.GetStr("digest");
            if (digest.rfind("sha256:", 0) == 0) r.sha256 = digest.substr(7);
            break;
        }
    r.ok = !r.version.empty() && !r.pageUrl.empty();
    if (!r.ok) r.error = tx(L"Sürüm bilgisi eksik", L"Release information is incomplete");
    return r;
}

Release CheckLatest()
{
    std::string body;
    std::wstring error;
    DWORD status = HttpGet(kHost, kLatestPath, [&](const char *p, DWORD n) {
        body.append(p, n);
        return body.size() < (4u << 20);
    }, error);
    Log("update: GET latest -> HTTP %lu, %d bytes", status, (int)body.size());
    Release r;
    if (status != 200)
    {
        r.error = status ? tx(L"GitHub yanıtı: ", L"GitHub answered ") + std::to_wstring(status) : error;
        return r;
    }
    return ParseRelease(body);
}

std::string FileSha256(const std::wstring &path)
{
    std::string hex;
    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    FILE *f = _wfopen(path.c_str(), L"rb");
    if (f && BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) == 0 &&
        BCryptCreateHash(alg, &hash, nullptr, 0, nullptr, 0, 0) == 0)
    {
        std::vector<unsigned char> buf(64 * 1024);
        size_t n;
        bool ok = true;
        while (ok && (n = fread(buf.data(), 1, buf.size(), f)) > 0) ok = BCryptHashData(hash, buf.data(), (ULONG)n, 0) == 0;
        unsigned char digest[32];
        if (ok && BCryptFinishHash(hash, digest, sizeof digest, 0) == 0)
        {
            char b[3];
            for (unsigned char d : digest)
            {
                snprintf(b, sizeof b, "%02x", d);
                hex += b;
            }
        }
    }
    if (hash) BCryptDestroyHash(hash);
    if (alg) BCryptCloseAlgorithmProvider(alg, 0);
    if (f) fclose(f);
    return hex;
}

std::wstring DownloadInstaller(const Release &r, std::wstring &error)
{
    std::wstring host, path;
    if (r.assetUrl.empty() || !SplitUrl(r.assetUrl, host, path))
    {
        error = tx(L"Kurulum dosyası bulunamadı", L"No installer in the release");
        return {};
    }
    if (r.sha256.size() != 64)
    {
        error = tx(L"GitHub dosya özetini vermedi; güvenli olmadığı için kurulmadı",
                   L"GitHub gave no checksum for the file; not installed, to be safe");
        return {};
    }
    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    std::wstring file = std::wstring(tmp) + Widen(r.assetName);
    FILE *f = _wfopen(file.c_str(), L"wb");
    if (!f)
    {
        error = tx(L"Geçici dosya oluşturulamadı", L"Could not create a temporary file");
        return {};
    }
    size_t written = 0;
    DWORD status = HttpGet(host, path, [&](const char *p, DWORD n) {
        written += fwrite(p, 1, n, f);
        return written < (200u << 20);
    }, error);
    fclose(f);
    Log("update: download %s -> HTTP %lu, %d bytes", r.assetName.c_str(), status, (int)written);
    if (status != 200)
    {
        if (status) error = tx(L"İndirme başarısız: HTTP ", L"Download failed: HTTP ") + std::to_wstring(status);
        DeleteFileW(file.c_str());
        return {};
    }
    std::string got = FileSha256(file);
    if (Lower(Widen(got)) != Lower(Widen(r.sha256)))
    {
        Log("update: checksum mismatch %s vs %s", got.c_str(), r.sha256.c_str());
        error = tx(L"İndirilen dosya doğrulanamadı (SHA-256 tutmuyor); kurulmadı",
                   L"The download did not match its checksum (SHA-256); not installed");
        DeleteFileW(file.c_str());
        return {};
    }
    return file;
}

bool IsInstalledCopy()
{
    wchar_t loc[MAX_PATH * 2];
    DWORD size = sizeof loc;
    std::wstring key = std::wstring(L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\") + kAppId;
    if (RegGetValueW(HKEY_CURRENT_USER, key.c_str(), L"InstallLocation", RRF_RT_REG_SZ, nullptr, loc, &size) != ERROR_SUCCESS)
        return false;
    wchar_t exe[MAX_PATH];
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    std::wstring dir = exe;
    dir = dir.substr(0, dir.find_last_of(L'\\') + 1);
    std::wstring installed = loc;
    if (!installed.empty() && installed.back() != L'\\') installed += L'\\';
    return Lower(dir) == Lower(installed);
}

bool RunInstaller(const std::wstring &path, bool autostart, bool english)
{
    // /SILENT shows a small progress window; the installer closes this app itself and starts the new one.
    std::wstring args = L"/SILENT /SUPPRESSMSGBOXES /NORESTART /LANG=";
    args += english ? L"en" : L"tr";
    args += autostart ? L" /TASKS=\"autostart\"" : L" /TASKS=\"\"";
    HINSTANCE h = ShellExecuteW(nullptr, L"open", path.c_str(), args.c_str(), nullptr, SW_SHOWNORMAL);
    return (INT_PTR)h > 32;
}

} // namespace update
