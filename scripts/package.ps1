# Builds a zip to share: PhevyBattery.exe + engine\ + NOTICE.txt -> dist\PhevyBattery-<version>.zip
#   powershell -ExecutionPolicy Bypass -File scripts\package.ps1
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$Version = (Get-Content (Join-Path $root 'VERSION') -TotalCount 1).Trim()
foreach ($f in 'PhevyBattery.exe', 'NOTICE.txt', 'engine\BatteryHub.exe', 'engine\ENGINE_SOURCE.txt', 'engine\LICENSE.txt') {
    if (-not (Test-Path (Join-Path $root $f))) { throw "Missing $f (run build.bat and scripts\fetch-engine.ps1 first)" }
}
$stage = Join-Path $root 'build\package\PhevyBattery'
if (Test-Path (Split-Path $stage)) { Remove-Item (Split-Path $stage) -Recurse -Force }
New-Item -ItemType Directory $stage | Out-Null
Copy-Item (Join-Path $root 'PhevyBattery.exe'), (Join-Path $root 'NOTICE.txt') $stage
Copy-Item (Join-Path $root 'LICENSE') (Join-Path $stage 'LICENSE.txt')
Copy-Item (Join-Path $root 'engine') (Join-Path $stage 'engine') -Recurse
New-Item -ItemType Directory (Join-Path $root 'dist') -Force | Out-Null
$zip = Join-Path $root "dist\PhevyBattery-$Version.zip"
if (Test-Path $zip) { Remove-Item $zip }
Compress-Archive -Path $stage -DestinationPath $zip
Write-Host "Wrote $zip ($([math]::Round((Get-Item $zip).Length / 1MB, 2)) MB)"
