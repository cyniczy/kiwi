# Builds a public Kiwi release:
#   1. Release build of Kiwi (out\Release)
#   2. Installer wizard images (installer\assets)
#   3. Installer (Inno Setup)  -> release\Kiwi-<version>\Kiwi-<version>-Setup-x64.exe
#   4. README, release notes, licenses and SHA-256 checksums next to it
#
#   powershell -ExecutionPolicy Bypass -File tools\make_release.ps1 [-SkipBuild]

param([switch]$SkipBuild)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
Set-Location $root

$cmake = 'C:\Program Files\CMake\bin\cmake.exe'
$iscc = @("$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe",
          'C:\Program Files (x86)\Inno Setup 6\ISCC.exe') | Where-Object { Test-Path $_ } | Select-Object -First 1
if (-not $iscc) { throw 'Inno Setup 6 not found (winget install JRSoftware.InnoSetup)' }
$cefDir = Get-ChildItem $root -Directory -Filter 'cef_binary_*' | Select-Object -First 1

if (-not $SkipBuild) {
  & $cmake --build out --config Release --target Kiwi
  if ($LASTEXITCODE) { throw 'Kiwi build failed' }
}

# Version from the built executable (set in src\resource.h).
$fileVersion = (Get-Item out\Release\Kiwi.exe).VersionInfo.FileVersion
$version = ($fileVersion -split '\.')[0..2] -join '.'
$cefVersion = ($cefDir.Name -replace '^cef_binary_', '' -replace '_windows64$', '')
$outDir = Join-Path $root "release\Kiwi-$version"
Write-Host "Kiwi $version (CEF $cefVersion) -> $outDir"

# Start from an empty release folder.
if (Test-Path $outDir) { Remove-Item $outDir -Recurse -Force }
New-Item -ItemType Directory -Force $outDir | Out-Null

powershell -NoProfile -ExecutionPolicy Bypass -File tools\make_installer_images.ps1 | Out-Null
& $iscc /Q installer\kiwi.iss
if ($LASTEXITCODE) { throw 'Installer build failed' }

# Documentation and licenses.
(Get-Content installer\README.txt -Raw).Replace('{VERSION}', $version).Replace('{CEF}', $cefVersion) |
  Set-Content (Join-Path $outDir 'README.txt') -Encoding utf8
(Get-Content installer\RELEASE-NOTES.txt -Raw).Replace('{VERSION}', $version).Replace('{CEF}', $cefVersion).Replace('{DATE}', (Get-Date -Format 'yyyy-MM-dd')) |
  Set-Content (Join-Path $outDir 'RELEASE-NOTES.txt') -Encoding utf8
New-Item -ItemType Directory -Force (Join-Path $outDir 'licenses') | Out-Null
Copy-Item (Join-Path $cefDir.FullName 'LICENSE.txt') (Join-Path $outDir 'licenses\CEF-LICENSE.txt')
Copy-Item (Join-Path $cefDir.FullName 'CREDITS.html') (Join-Path $outDir 'licenses\Chromium-CREDITS.html')

# Checksums.
$setup = Get-Item (Join-Path $outDir "Kiwi-$version-Setup-x64.exe")
$hash = (Get-FileHash $setup.FullName -Algorithm SHA256).Hash.ToLower()
"$hash  $($setup.Name)" | Set-Content (Join-Path $outDir 'SHA256SUMS.txt') -Encoding ascii

Get-ChildItem $outDir -Recurse -File | Select-Object @{n='File';e={$_.FullName.Substring($outDir.Length+1)}}, @{n='MB';e={[math]::Round($_.Length/1MB,2)}} | Format-Table -AutoSize
Write-Host "SHA-256: $hash"
