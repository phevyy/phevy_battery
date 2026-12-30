# Writes the winget manifest of the current version to dist\winget\ from the built installer.
#   powershell -ExecutionPolicy Bypass -File scripts\winget-manifest.ps1
# The hash is that of dist\PhevyBattery-Setup-<version>.exe: it must be the very file attached to the GitHub
# release, and that file must not be replaced after the manifest is accepted by microsoft/winget-pkgs.
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$version = (Get-Content (Join-Path $root 'VERSION') -TotalCount 1).Trim()
$installer = Join-Path $root "dist\PhevyBattery-Setup-$version.exe"
if (-not (Test-Path $installer)) { throw "Missing $installer (run scripts\build-installer.ps1 first)" }
$sha = (Get-FileHash $installer -Algorithm SHA256).Hash
$id = 'Phevy.PhevyBattery'
$repo = 'https://github.com/phevyy/phevy_battery'
$out = Join-Path $root "dist\winget\$version"
New-Item -ItemType Directory -Force $out | Out-Null

function Write-Manifest($name, $type, $body) {
    $text = "# yaml-language-server: `$schema=https://aka.ms/winget-manifest.$type.1.10.0.schema.json`n" +
            "PackageIdentifier: $id`nPackageVersion: $version`n" + $body.Replace("`r", '').TrimEnd() +
            "`nManifestType: $type`nManifestVersion: 1.10.0`n"
    [IO.File]::WriteAllText((Join-Path $out $name), $text, (New-Object Text.UTF8Encoding $false))
}

Write-Manifest "$id.yaml" 'version' @"
DefaultLocale: en-US
"@

Write-Manifest "$id.installer.yaml" 'installer' @"
InstallerType: inno
Scope: user
MinimumOSVersion: 10.0.0.0
ProductCode: '{8C5B2E7A-4F1D-4B3A-9E62-6A1F0D2C7B45}_is1'
Installers:
- Architecture: x64
  InstallerUrl: $repo/releases/download/v$version/PhevyBattery-Setup-$version.exe
  InstallerSha256: $sha
"@

Write-Manifest "$id.locale.en-US.yaml" 'defaultLocale' @"
PackageLocale: en-US
Publisher: Phevy
PublisherUrl: https://github.com/phevyy
PackageName: Phevy Battery
PackageUrl: $repo
License: MIT (bundles the GPL-3.0 BatteryHub engine as a separate program)
LicenseUrl: $repo/blob/main/NOTICE.txt
ShortDescription: Battery level, remaining time and health of wireless mice and headsets on the taskbar.
Tags:
- battery
- bluetooth
- headset
- mouse
- taskbar
"@

Write-Host "Wrote $out"
