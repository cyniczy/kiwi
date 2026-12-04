# Builds the installer wizard bitmaps from the exact 26x26 pixel-art logo
# (src\branding\kiwi-26.png), scaled by whole numbers with nearest-neighbour
# sampling so the pixels stay crisp. Output: installer\assets\*.bmp
#
#   powershell -ExecutionPolicy Bypass -File tools\make_installer_images.ps1

$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
$root = Split-Path $PSScriptRoot -Parent
$logo = [System.Drawing.Bitmap]::FromFile((Join-Path $root 'src\branding\kiwi-26.png'))
$outDir = Join-Path $root 'installer\assets'
New-Item -ItemType Directory -Force $outDir | Out-Null

function New-WizardBitmap([int]$w, [int]$h, [int]$scale, [System.Drawing.Color]$bg, [string]$name, [double]$yFrac = 0.5) {
  $bmp = New-Object System.Drawing.Bitmap $w, $h, ([System.Drawing.Imaging.PixelFormat]::Format24bppRgb)
  $g = [System.Drawing.Graphics]::FromImage($bmp)
  $g.Clear($bg)
  $g.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::NearestNeighbor
  $g.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::Half
  $size = $logo.Width * $scale
  $x = [int](($w - $size) / 2); $y = [int](($h - $size) * $yFrac)
  $g.DrawImage($logo, (New-Object System.Drawing.Rectangle $x, $y, $size, $size))
  $g.Dispose()
  $bmp.Save((Join-Path $outDir $name), [System.Drawing.Imaging.ImageFormat]::Bmp)
  $bmp.Dispose()
  "wrote $name ($w x $h, logo x$scale)"
}

$white = [System.Drawing.Color]::White
$frame = [System.Drawing.Color]::FromArgb(255, 0x0f, 0x0f, 0x10)   # Kiwi window frame

# Header image (top-right of every page): 55x55 at 100 %, 110x110 at 200 %.
New-WizardBitmap 55 55 2 $white 'wizard-small-100.bmp'
New-WizardBitmap 110 110 4 $white 'wizard-small-200.bmp'
# Welcome/finish side panel: 164x314 at 100 %, 328x628 at 200 %.
New-WizardBitmap 164 314 5 $frame 'wizard-large-100.bmp' 0.42
New-WizardBitmap 328 628 10 $frame 'wizard-large-200.bmp' 0.42
$logo.Dispose()
