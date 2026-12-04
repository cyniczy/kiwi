# Creates (or updates) a "Kiwi" shortcut on the desktop pointing at the built
# Kiwi.exe. The shortcut uses the icon embedded in Kiwi.exe.
#
# Usage (from the project root):
#   powershell -ExecutionPolicy Bypass -File tools\create_shortcut.ps1 [-Config Release]

param([string]$Config = 'Release')

$root = Split-Path -Parent $PSScriptRoot
$exe = Join-Path $root "out\$Config\Kiwi.exe"
if (-not (Test-Path $exe)) { throw "Kiwi.exe not found at $exe - build first." }

$desktop = [Environment]::GetFolderPath('Desktop')
$lnkPath = Join-Path $desktop 'Kiwi.lnk'

$shell = New-Object -ComObject WScript.Shell
$lnk = $shell.CreateShortcut($lnkPath)
$lnk.TargetPath = $exe
$lnk.WorkingDirectory = Split-Path $exe
$lnk.IconLocation = "$exe,0"
$lnk.Description = 'Kiwi web browser'
$lnk.Save()
Write-Host "Shortcut: $lnkPath -> $exe"
