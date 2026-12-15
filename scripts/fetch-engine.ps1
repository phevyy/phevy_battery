# Downloads the BatteryHub engine (unmodified official release, GPL-3.0) into engine\ and verifies it.
#   powershell -ExecutionPolicy Bypass -File scripts\fetch-engine.ps1
# To move to a newer engine: change $Version and $Sha256 (from the release's SHA256SUMS.txt).
$ErrorActionPreference = 'Stop'
$Version = '1.1.4'
$Sha256  = '79bf48add45651fe11eaa38f097aeba5cfe369388b57779682641bfccd3e460c'
$Repo    = 'krisgfx9/Wireless-Device-Battery-Monitor'

$root   = Split-Path -Parent $PSScriptRoot
$engine = Join-Path $root 'engine'
$zip    = Join-Path ([IO.Path]::GetTempPath()) "BatteryHub-$Version-portable.zip"
$url    = "https://github.com/$Repo/releases/download/v$Version/BatteryHub-$Version-portable.zip"

Write-Host "Downloading $url"
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
Invoke-WebRequest -Uri $url -OutFile $zip -UseBasicParsing
$got = (Get-FileHash $zip -Algorithm SHA256).Hash.ToLower()
if ($got -ne $Sha256) { Remove-Item $zip; throw "SHA-256 mismatch: got $got, expected $Sha256" }

if (Test-Path $engine) { Remove-Item $engine -Recurse -Force }
New-Item -ItemType Directory $engine | Out-Null
Expand-Archive $zip -DestinationPath $engine
Remove-Item $zip

@"
BatteryHub $Version - battery engine used by Phevy Battery
===========================================================

The files in this folder are the official, UNMODIFIED BatteryHub $Version portable release
by krisgfx, licensed under the GNU General Public License v3.0 or later (see LICENSE.txt).
HeadsetControl is included by BatteryHub under its own license (see THIRD_PARTY_NOTICES.txt).

Phevy Battery runs BatteryHub.exe as a separate program ("BatteryHub.exe --json") and reads
its output. Phevy Battery itself is a separate work and is not covered by this license.

Corresponding source code for this exact version:
  https://github.com/$Repo/tree/v$Version
  https://github.com/$Repo/archive/refs/tags/v$Version.zip
Release: https://github.com/$Repo/releases/tag/v$Version
SHA-256 of BatteryHub-$Version-portable.zip: $Sha256
"@ | Set-Content -Encoding utf8 (Join-Path $engine 'ENGINE_SOURCE.txt')

Write-Host "Engine ready in $engine"
Get-ChildItem $engine | Format-Table Name, Length -AutoSize
