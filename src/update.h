#pragma once
// Updates from GitHub Releases (phevyy/phevy_battery).
//
// Once a day the app asks the GitHub API for the latest release: one small HTTPS request, nothing about
// the user or the devices is sent. When a newer version exists the user is told; on request the installer
// is downloaded, checked against the SHA-256 GitHub publishes for it (no match, no install), and run
// silently: it closes the app cleanly, updates it and starts it again. A copy that was not installed by the
// installer (portable zip, a build folder) opens the release page instead.
#include <string>

namespace update {

struct Release
{
    bool ok = false;
    std::string version;   // "0.2.0"
    std::string pageUrl;   // release page
    std::string assetUrl;  // installer download
    std::string assetName; // "PhevyBattery-Setup-0.2.0.exe"
    std::string sha256;    // lowercase hex, from GitHub's asset digest; empty if GitHub gave none
    std::wstring error;
};

// Blocking (a few seconds at most); call from a worker thread.
Release CheckLatest();

// "0.10.0" > "0.9.3"; a leading "v" is ignored. <0, 0, >0 like strcmp.
int CompareVersions(const std::string &a, const std::string &b);

// Parses the GitHub API answer for a release (exposed for tests).
Release ParseRelease(const std::string &json);

// Downloads the installer to %TEMP% and checks its SHA-256. Blocking. Returns the file path, empty on error.
std::wstring DownloadInstaller(const Release &r, std::wstring &error);

// SHA-256 of a file as lowercase hex, empty on error.
std::string FileSha256(const std::wstring &path);

// True when this exe is the one the installer put in place (so it can update itself).
bool IsInstalledCopy();

// Runs the downloaded installer silently, keeping "start with Windows" and the language.
bool RunInstaller(const std::wstring &path, bool autostart, bool english);

} // namespace update
