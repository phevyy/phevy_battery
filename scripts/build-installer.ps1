# Builds dist\PhevyBattery-Setup-<version>.exe with Inno Setup (scoop install extras/inno-setup).
#   powershell -ExecutionPolicy Bypass -File scripts\build-installer.ps1
# Needs PhevyBattery.exe (build.bat) and engine\ (scripts\fetch-engine.ps1).
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$version = (Get-Content (Join-Path $root 'VERSION') -TotalCount 1).Trim()
foreach ($f in 'PhevyBattery.exe', 'NOTICE.txt', 'engine\BatteryHub.exe', 'engine\LICENSE.txt', 'engine\ENGINE_SOURCE.txt') {
    if (-not (Test-Path (Join-Path $root $f))) { throw "Missing $f (run build.bat and scripts\fetch-engine.ps1 first)" }
}
$iscc = (Get-Command ISCC.exe -ErrorAction SilentlyContinue).Source
if (-not $iscc) { $iscc = Join-Path $env:USERPROFILE 'scoop\apps\inno-setup\current\ISCC.exe' }
if (-not (Test-Path $iscc)) { throw 'Inno Setup not found: scoop install extras/inno-setup' }
& $iscc "/DAppVersion=$version" /Qp (Join-Path $root 'installer\PhevyBattery.iss')
if ($LASTEXITCODE -ne 0) { throw "ISCC failed ($LASTEXITCODE)" }
$out = Join-Path $root "dist\PhevyBattery-Setup-$version.exe"
Write-Host ("Wrote {0} ({1:N2} MB)" -f $out, ((Get-Item $out).Length / 1MB))
