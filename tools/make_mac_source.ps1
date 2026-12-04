# Kiwi - packs the source needed to build Kiwi on a Mac into
#   release\Kiwi-<version>\Kiwi-<version>-mac-source.zip
#
# Contains src\ and tools\mac\ only (no CEF, no build output, no profiles).
# Text files get Unix line endings and the build script is marked executable,
# so the zip unpacks cleanly on macOS. See tools\mac\BUILD-ON-MAC.md.
#
#   powershell -ExecutionPolicy Bypass -File tools\make_mac_source.ps1

$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression
Add-Type -AssemblyName System.IO.Compression.FileSystem

$root = Split-Path -Parent $PSScriptRoot
$resource = Get-Content (Join-Path $root 'src\resource.h') -Raw
if ($resource -notmatch '#define KIWI_VERSION_STR "(\d+\.\d+\.\d+)') {
  throw 'KIWI_VERSION_STR not found in src\resource.h'
}
$version = $Matches[1]

$outDir = Join-Path $root "release\Kiwi-$version"
New-Item -ItemType Directory -Force $outDir | Out-Null
$zipPath = Join-Path $outDir "Kiwi-$version-mac-source.zip"
if (Test-Path $zipPath) { Remove-Item $zipPath -Force }

$textExt = @('.sh', '.cc', '.h', '.mm', '.txt', '.md', '.in', '.plist',
             '.js', '.css', '.html', '.rc', '.manifest', '.ps1')
$top = "Kiwi-$version-src"

$files = @(Get-ChildItem -Recurse -File (Join-Path $root 'src')) +
         @(Get-ChildItem -Recurse -File (Join-Path $root 'tools\mac'))

$zip = [System.IO.Compression.ZipFile]::Open($zipPath, 'Create')
try {
  foreach ($f in $files) {
    $rel = $f.FullName.Substring($root.Length + 1).Replace('\', '/')
    $entry = $zip.CreateEntry("$top/$rel", 'Optimal')
    # Unix permissions: rwxr-xr-x for scripts, rw-r--r-- otherwise.
    $mode = if ($f.Extension -eq '.sh') { 0x81ED } else { 0x81A4 }
    $entry.ExternalAttributes = $mode -shl 16
    $bytes = [System.IO.File]::ReadAllBytes($f.FullName)
    if ($textExt -contains $f.Extension.ToLower()) {
      $text = [System.Text.Encoding]::UTF8.GetString($bytes).TrimStart([char]0xFEFF).Replace("`r`n", "`n")
      $bytes = (New-Object System.Text.UTF8Encoding($false)).GetBytes($text)
    }
    $s = $entry.Open()
    try { $s.Write($bytes, 0, $bytes.Length) } finally { $s.Dispose() }
  }
} finally {
  $zip.Dispose()
}

$size = '{0:N1} KB' -f ((Get-Item $zipPath).Length / 1KB)
Write-Host "Mac source package: $zipPath ($size, $($files.Count) files)"
Write-Host "On the Mac: unzip it, cd into $top, run: bash tools/mac/build_mac.sh"
