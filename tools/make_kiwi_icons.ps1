# Generates Kiwi's icon assets from the original logo (src/branding/kiwi-logo-original.png).
#
# The logo is pixel art (a 26x26 grid) that was enlarged with smoothed edges.
# This script recovers the exact grid by sampling the centre of every cell
# (no redrawing or recoloring), verifies the result against the original, and
# renders each icon size from it:
#   - sizes that fit a whole-number scale well are rendered pixel-perfect
#     (nearest neighbor), e.g. 32, 64, 96, 128, 256;
#   - smaller/odd sizes are high-quality resampled, like the original itself.
# Aspect ratio is always kept (square), centred on a transparent canvas.
#
# Usage (from the project root):
#   powershell -ExecutionPolicy Bypass -File tools\make_kiwi_icons.ps1

$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing

$root    = Split-Path -Parent $PSScriptRoot
$brand   = Join-Path $root 'src\branding'
$srcPath = Join-Path $brand 'kiwi-logo-original.png'
$Grid    = 26

$src = [System.Drawing.Bitmap]::FromFile($srcPath)

# --- 1. Bounding box of the opaque logo ------------------------------------
$minX = $src.Width; $minY = $src.Height; $maxX = -1; $maxY = -1
for ($y = 0; $y -lt $src.Height; $y++) {
  for ($x = 0; $x -lt $src.Width; $x++) {
    if ($src.GetPixel($x, $y).A -ge 128) {
      if ($x -lt $minX) { $minX = $x }; if ($x -gt $maxX) { $maxX = $x }
      if ($y -lt $minY) { $minY = $y }; if ($y -gt $maxY) { $maxY = $y }
    }
  }
}
$cellW = ($maxX - $minX + 1) / $Grid
$cellH = ($maxY - $minY + 1) / $Grid

# --- 2. Sample each cell: most common color in the cell's inner area -------
$sprite = New-Object System.Drawing.Bitmap $Grid, $Grid, ([System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
$margin = [Math]::Floor([Math]::Min($cellW, $cellH) * 0.3)
for ($gy = 0; $gy -lt $Grid; $gy++) {
  for ($gx = 0; $gx -lt $Grid; $gx++) {
    $cx = [int]($minX + ($gx + 0.5) * $cellW); $cy = [int]($minY + ($gy + 0.5) * $cellH)
    $counts = @{}
    for ($dy = -$margin; $dy -le $margin; $dy++) {
      for ($dx = -$margin; $dx -le $margin; $dx++) {
        $c = $src.GetPixel($cx + $dx, $cy + $dy)
        $k = if ($c.A -lt 128) { 0 } else { [System.Drawing.Color]::FromArgb(255, $c.R, $c.G, $c.B).ToArgb() }
        $counts[$k] = 1 + [int]$counts[$k]
      }
    }
    $best = ($counts.GetEnumerator() | Sort-Object Value -Descending | Select-Object -First 1).Key
    $sprite.SetPixel($gx, $gy, [System.Drawing.Color]::FromArgb([int]$best))
  }
}

# --- 3. Verify: every sampled pixel must match the original cell interior --
$checked = 0; $bad = 0
for ($gy = 0; $gy -lt $Grid; $gy++) {
  for ($gx = 0; $gx -lt $Grid; $gx++) {
    $want = $sprite.GetPixel($gx, $gy)
    $cx = [int]($minX + ($gx + 0.5) * $cellW); $cy = [int]($minY + ($gy + 0.5) * $cellH)
    foreach ($d in @(@(0,0), @(-4,-4), @(4,4), @(-4,4), @(4,-4))) {
      $c = $src.GetPixel($cx + $d[0], $cy + $d[1]); $checked++
      if ($want.A -eq 0) { if ($c.A -ge 128) { $bad++ } }
      elseif ([Math]::Abs($c.R - $want.R) + [Math]::Abs($c.G - $want.G) + [Math]::Abs($c.B - $want.B) -gt 6 -or $c.A -lt 250) { $bad++ }
    }
  }
}
$src.Dispose()
if ($bad -gt 0) { throw "Grid recovery mismatch: $bad of $checked samples differ" }
Write-Host "Recovered ${Grid}x${Grid} grid; $checked samples match the original exactly."

# --- 4. Rendering helpers ---------------------------------------------------
function New-Icon([int]$size) {
  $bmp = New-Object System.Drawing.Bitmap $size, $size, ([System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
  $g = [System.Drawing.Graphics]::FromImage($bmp)
  $g.Clear([System.Drawing.Color]::Transparent)
  $g.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::Half
  $k = [Math]::Floor($size / $Grid)
  if ($k -ge 1 -and ($Grid * $k) / $size -ge 0.8) {
    # Pixel-perfect whole-number scale.
    $g.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::NearestNeighbor
    $t = $Grid * $k
  } else {
    # Smooth resample from a crisp 16x enlargement.
    $g.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
    $t = [Math]::Max(1, [Math]::Round($size * 0.92))
  }
  $off = [Math]::Floor(($size - $t) / 2)
  if ($g.InterpolationMode -eq [System.Drawing.Drawing2D.InterpolationMode]::NearestNeighbor) {
    $g.DrawImage($sprite, (New-Object System.Drawing.Rectangle $off, $off, $t, $t))
  } else {
    $big = New-Object System.Drawing.Bitmap ($Grid * 16), ($Grid * 16), ([System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $gb = [System.Drawing.Graphics]::FromImage($big)
    $gb.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::NearestNeighbor
    $gb.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::Half
    $gb.DrawImage($sprite, 0, 0, $Grid * 16, $Grid * 16); $gb.Dispose()
    $g.DrawImage($big, (New-Object System.Drawing.Rectangle $off, $off, $t, $t)); $big.Dispose()
  }
  $g.Dispose()
  return $bmp
}

function Get-PngBytes($bmp) {
  $ms = New-Object System.IO.MemoryStream
  $bmp.Save($ms, [System.Drawing.Imaging.ImageFormat]::Png)
  return ,$ms.ToArray()
}

function Write-Png([int]$size, [string]$path) {
  $bmp = New-Icon $size; $bmp.Save($path, [System.Drawing.Imaging.ImageFormat]::Png); $bmp.Dispose()
}

# --- 5. Multi-resolution .ico (PNG-compressed entries) ---------------------
$sizes = 16, 20, 24, 32, 40, 48, 64, 96, 128, 256
$images = foreach ($s in $sizes) { $b = New-Icon $s; ,(Get-PngBytes $b); $b.Dispose() }
$fs = [System.IO.File]::Create((Join-Path $brand 'kiwi.ico'))
$w = New-Object System.IO.BinaryWriter $fs
$w.Write([uint16]0); $w.Write([uint16]1); $w.Write([uint16]$sizes.Count)
$offset = 6 + 16 * $sizes.Count
for ($i = 0; $i -lt $sizes.Count; $i++) {
  $s = $sizes[$i]; $dim = if ($s -ge 256) { 0 } else { $s }
  $w.Write([byte]$dim); $w.Write([byte]$dim); $w.Write([byte]0); $w.Write([byte]0)
  $w.Write([uint16]1); $w.Write([uint16]32)
  $w.Write([uint32]$images[$i].Length); $w.Write([uint32]$offset)
  $offset += $images[$i].Length
}
foreach ($img in $images) { $w.Write($img) }
$w.Close()

# --- 6. PNGs: window icons (embedded in Kiwi.dll) -------------------------
$sprite.Save((Join-Path $brand 'kiwi-26.png'), [System.Drawing.Imaging.ImageFormat]::Png)
Write-Png 16 (Join-Path $brand 'kiwi-16.png')
Write-Png 32 (Join-Path $brand 'kiwi-32.png')
Write-Png 48 (Join-Path $brand 'kiwi-48.png')
Write-Png 64 (Join-Path $brand 'kiwi-64.png')
Write-Png 256 (Join-Path $brand 'kiwi-256.png')

# --- 7. macOS .icns (PNG entries, same rendering rules) -------------------
# Each entry: 4-byte type, 4-byte big-endian length (incl. header), PNG data.
$icnsTypes = [ordered]@{
  'icp4' = 16; 'icp5' = 32; 'ic11' = 32; 'icp6' = 64; 'ic12' = 64
  'ic07' = 128; 'ic08' = 256; 'ic13' = 256; 'ic09' = 512; 'ic14' = 512; 'ic10' = 1024
}
function Write-BE32($writer, [uint32]$v) {
  $b = [BitConverter]::GetBytes($v); [Array]::Reverse($b); $writer.Write($b)
}
$pngBySize = @{}
foreach ($s in ($icnsTypes.Values | Sort-Object -Unique)) { $b = New-Icon $s; $pngBySize[$s] = Get-PngBytes $b; $b.Dispose() }
$total = 8; foreach ($t in $icnsTypes.Keys) { $total += 8 + $pngBySize[$icnsTypes[$t]].Length }
$fs = [System.IO.File]::Create((Join-Path $brand 'kiwi.icns'))
$w = New-Object System.IO.BinaryWriter $fs
$w.Write([Text.Encoding]::ASCII.GetBytes('icns')); Write-BE32 $w $total
foreach ($t in $icnsTypes.Keys) {
  $png = $pngBySize[$icnsTypes[$t]]
  $w.Write([Text.Encoding]::ASCII.GetBytes($t)); Write-BE32 $w (8 + $png.Length); $w.Write($png)
}
$w.Close()

$sprite.Dispose()
Write-Host "Wrote kiwi.ico ($($sizes -join ', ') px), kiwi.icns (16-1024 px) and PNGs to $brand"
