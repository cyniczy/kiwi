# Kiwi performance benchmark.
#
# Drives a Kiwi build through its own UI (via the Chromium DevTools protocol on
# --remote-debugging-port) and measures startup, page-load timings, RAM and
# idle CPU. Each run uses its own throw-away profile so builds are compared
# under the same conditions.
#
# Usage (from the project root):
#   powershell -ExecutionPolicy Bypass -File tools\bench\kiwi_bench.ps1 `
#       -Exe out\Release\Kiwi.exe -Label after -Out bench\after.json [-ExtraArgs "..."]

param(
  [Parameter(Mandatory)] [string]$Exe,
  [string]$Label = 'run',
  [string]$Out = '',
  [string]$ExtraArgs = '',
  [int]$StartupRuns = 5,
  [int]$GoogleRuns = 5,
  [int]$SettleSeconds = 20,
  [int]$CpuSeconds = 30,
  [int]$SaverWaitSeconds = 0      # >0: also measure RAM after the memory saver acts
)

$ErrorActionPreference = 'Stop'
$Port = 9222
$Exe = (Resolve-Path $Exe).Path
$ProcName = [IO.Path]::GetFileNameWithoutExtension($Exe)

$Sites = @(
  'https://www.google.com/',
  'https://en.wikipedia.org/wiki/Kiwifruit',
  'https://github.com/',
  'https://www.youtube.com/',
  'https://news.ycombinator.com/',
  'https://stackoverflow.com/questions',
  'https://www.bbc.com/news',
  'https://developer.mozilla.org/en-US/',
  'https://www.reddit.com/',
  'https://www.amazon.com/'
)

# ---------------------------------------------------------------- CDP helpers

function Get-Targets {
  # PowerShell 5.1 returns the JSON array as one object; unroll it.
  try { $r = Invoke-RestMethod "http://127.0.0.1:$Port/json/list" -TimeoutSec 3; return @($r | ForEach-Object { $_ }) } catch { return @() }
}

function Invoke-Eval([string]$WsUrl, [string]$Expr, [int]$TimeoutMs = 15000) {
  $ws = New-Object System.Net.WebSockets.ClientWebSocket
  $ct = [Threading.CancellationToken]::None
  try {
    if (-not $ws.ConnectAsync([Uri]$WsUrl, $ct).Wait($TimeoutMs)) { throw "connect timeout" }
    $msg = @{ id = 1; method = 'Runtime.evaluate'; params = @{ expression = $Expr; returnByValue = $true; awaitPromise = $true } } | ConvertTo-Json -Depth 5 -Compress
    $bytes = [Text.Encoding]::UTF8.GetBytes($msg)
    if (-not $ws.SendAsync([ArraySegment[byte]]$bytes, 'Text', $true, $ct).Wait($TimeoutMs)) { throw "send timeout" }
    $buf = New-Object byte[] 1048576; $sb = New-Object Text.StringBuilder
    do {
      $task = $ws.ReceiveAsync([ArraySegment[byte]]$buf, $ct)
      if (-not $task.Wait($TimeoutMs)) { throw "receive timeout" }
      $sb.Append([Text.Encoding]::UTF8.GetString($buf, 0, $task.Result.Count)) | Out-Null
    } until ($task.Result.EndOfMessage)
    $r = $sb.ToString() | ConvertFrom-Json
    if ($r.result.exceptionDetails) { throw "JS error: $($r.result.exceptionDetails.text)" }
    return $r.result.result.value
  } finally { $ws.Dispose() }
}

function Get-UiTarget { Get-Targets | Where-Object { $_.url -like '*ui/index.html' } | Select-Object -First 1 }
function Invoke-Ui([string]$Expr) { Invoke-Eval (Get-UiTarget).webSocketDebuggerUrl $Expr }

function Wait-Until([scriptblock]$Cond, [int]$TimeoutSec = 30, [int]$PollMs = 100) {
  $sw = [Diagnostics.Stopwatch]::StartNew()
  while ($sw.Elapsed.TotalSeconds -lt $TimeoutSec) {
    try { if (& $Cond) { return $true } } catch {}
    Start-Sleep -Milliseconds $PollMs
  }
  return $false
}

# All tabs idle (no spinner in the UI strip).
function Wait-TabsIdle([int]$TimeoutSec = 30) {
  Wait-Until { (Invoke-Ui "document.querySelectorAll('.tab .spinner').length") -eq 0 } $TimeoutSec 250 | Out-Null
}

function Open-Tab([string]$Url) {
  Invoke-Ui "document.getElementById('newTab').click()" | Out-Null
  Start-Sleep -Milliseconds 300
  Navigate-Active $Url
}

function Navigate-Active([string]$Url) {
  Invoke-Ui "(()=>{const a=document.getElementById('address');a.focus();a.value='$Url';a.dispatchEvent(new Event('input'));document.getElementById('omnibox').requestSubmit();})()" | Out-Null
}

# Navigation Timing + paint for the page whose URL starts with $Prefix.
$TimingJs = @'
(() => {
  const n = performance.getEntriesByType('navigation')[0];
  const fcp = performance.getEntriesByName('first-contentful-paint')[0];
  return JSON.stringify({
    timeOrigin: performance.timeOrigin,
    dns: n.domainLookupEnd - n.domainLookupStart,
    connect: n.connectEnd - n.connectStart,
    tls: n.secureConnectionStart > 0 ? n.connectEnd - n.secureConnectionStart : 0,
    ttfb: n.responseStart - n.startTime,
    response: n.responseEnd - n.startTime,
    dcl: n.domContentLoadedEventEnd - n.startTime,
    load: n.loadEventEnd - n.startTime,
    fcp: fcp ? fcp.startTime : null,
    protocol: n.nextHopProtocol,
    transfer: n.transferSize
  });
})()
'@

function Get-PageTiming([string]$Prefix) {
  $t = Get-Targets | Where-Object { $_.type -eq 'page' -and $_.url -like "$Prefix*" } | Select-Object -First 1
  if (-not $t) { return $null }
  $ok = Wait-Until { (Invoke-Eval $t.webSocketDebuggerUrl "performance.getEntriesByType('navigation')[0].loadEventEnd > 0") } 30 200
  return (Invoke-Eval $t.webSocketDebuggerUrl $TimingJs) | ConvertFrom-Json
}

# --------------------------------------------------------- Process helpers

function Get-KiwiProcs { @(Get-Process $ProcName -ErrorAction SilentlyContinue) }

function Get-Mem {
  $p = Get-KiwiProcs
  [pscustomobject]@{
    processes = $p.Count
    privateMB = [math]::Round((($p | Measure-Object PrivateMemorySize64 -Sum).Sum) / 1MB, 1)
    workingSetMB = [math]::Round((($p | Measure-Object WorkingSet64 -Sum).Sum) / 1MB, 1)
  }
}

function Get-CpuPercent([int]$Seconds) {
  $b = 0; foreach ($p in Get-KiwiProcs) { $b += $p.TotalProcessorTime.TotalMilliseconds }
  Start-Sleep -Seconds $Seconds
  $a = 0; foreach ($p in Get-KiwiProcs) { try { $a += $p.TotalProcessorTime.TotalMilliseconds } catch {} }
  # Percent of ONE CPU core, averaged over the window.
  return [math]::Round(($a - $b) / ($Seconds * 1000) * 100, 2)
}

function Stop-Kiwi {
  Get-KiwiProcs | Stop-Process -Force -ErrorAction SilentlyContinue
  Wait-Until { (Get-KiwiProcs).Count -eq 0 } 20 200 | Out-Null
  Start-Sleep -Milliseconds 500
}

# Profiles live in a temp LOCALAPPDATA so the user's Kiwi profile is untouched.
$ProfileRoot = Join-Path $env:TEMP "kiwi-bench-$Label"
function Start-Kiwi([switch]$FreshProfile) {
  if ($FreshProfile -and (Test-Path $ProfileRoot)) { Remove-Item -Recurse -Force $ProfileRoot }
  New-Item -ItemType Directory -Force $ProfileRoot | Out-Null
  $saved = $env:LOCALAPPDATA; $env:LOCALAPPDATA = $ProfileRoot
  try {
    $argList = "--remote-debugging-port=$Port $ExtraArgs".Trim()
    $proc = Start-Process $Exe -ArgumentList $argList -PassThru
  } finally { $env:LOCALAPPDATA = $saved }
  if (-not (Wait-Until { (Get-UiTarget) -ne $null -and (Invoke-Ui "document.querySelectorAll('.tab').length") -ge 1 } 30 50)) { throw "Kiwi UI did not come up" }
  return $proc
}

function Median($xs) { $s = @($xs | Where-Object { $_ -ne $null } | Sort-Object); if ($s.Count -eq 0) { return $null }; return $s[[int][math]::Floor(($s.Count - 1) / 2)] }

# ---------------------------------------------------------------- Benchmarks

$result = [ordered]@{ label = $Label; exe = $Exe; date = (Get-Date).ToString('s'); extraArgs = $ExtraArgs }
Stop-Kiwi

# 1/3. Startup: process start -> first tab (Google) first contentful paint.
Write-Host "[$Label] startup x$StartupRuns"
$startups = @()
for ($i = 0; $i -lt $StartupRuns; $i++) {
  $proc = Start-Kiwi -FreshProfile:($i -eq 0)
  $startEpoch = ([DateTimeOffset]$proc.StartTime).ToUnixTimeMilliseconds()
  $t = $null
  Wait-Until { ($script:t = Get-PageTiming 'https://www.google.com') -ne $null -and $script:t.fcp -ne $null } 30 200 | Out-Null
  $ui = (Invoke-Ui "JSON.stringify({o:performance.timeOrigin, l:performance.getEntriesByType('navigation')[0].loadEventEnd})") | ConvertFrom-Json
  $startups += [pscustomobject]@{
    run = $i; coldProfile = ($i -eq 0)
    uiReadyMs = [math]::Round($ui.o + $ui.l - $startEpoch)
    firstPaintMs = [math]::Round($t.timeOrigin + $t.fcp - $startEpoch)
    firstLoadMs = [math]::Round($t.timeOrigin + $t.load - $startEpoch)
    googleNav = $t
  }
  Stop-Kiwi
}
$result.startup = $startups
$warm = $startups | Where-Object { -not $_.coldProfile }
$result.startupSummary = [ordered]@{
  uiReadyMs_median = Median ($warm.uiReadyMs)
  firstPaintMs_median = Median ($warm.firstPaintMs)
  firstLoadMs_median = Median ($warm.firstLoadMs)
  coldProfile_firstPaintMs = ($startups | Where-Object coldProfile).firstPaintMs
}

# 2/3/4. Google navigations in an open tab (warm profile, repeated).
Write-Host "[$Label] google x$GoogleRuns"
Start-Kiwi | Out-Null
Wait-TabsIdle 30
Start-Sleep -Seconds 2
$navs = @()
for ($i = 0; $i -lt $GoogleRuns; $i++) {
  Navigate-Active 'https://example.com/'
  Wait-Until { (Get-Targets | Where-Object { $_.url -like 'https://example.com*' }) -ne $null } 20 100 | Out-Null
  Wait-TabsIdle 20; Start-Sleep -Milliseconds 500
  Navigate-Active "https://www.google.com/?kb=$i"
  Wait-Until { (Get-Targets | Where-Object { $_.url -like "https://www.google.com/?kb=$i*" }) -ne $null } 20 100 | Out-Null
  $navs += Get-PageTiming "https://www.google.com/?kb=$i"
  Start-Sleep -Milliseconds 500
}
$result.googleNavs = $navs
$result.googleSummary = [ordered]@{
  fcpMs_median = Median ($navs.fcp); loadMs_median = Median ($navs.load)
  ttfbMs_median = Median ($navs.ttfb); dclMs_median = Median ($navs.dcl)
  dnsMs_median = Median ($navs.dns); connectMs_median = Median ($navs.connect)
  protocol = ($navs | Select-Object -First 1).protocol
}

# 5. Idle RAM with one tab.
Navigate-Active 'https://www.google.com/'
Wait-TabsIdle 20
Start-Sleep -Seconds $SettleSeconds
$result.idle1Tab = Get-Mem
Write-Host "[$Label] idle 1 tab: $($result.idle1Tab.privateMB) MB private"
$result.idleCpu1TabPct = Get-CpuPercent 15

# 6/7. 5 and 10 tabs.
for ($i = 1; $i -lt 5; $i++) { Open-Tab $Sites[$i]; Wait-TabsIdle 25 }
Start-Sleep -Seconds $SettleSeconds
$result.tabs5 = Get-Mem
Write-Host "[$Label] 5 tabs: $($result.tabs5.privateMB) MB private"
for ($i = 5; $i -lt 10; $i++) { Open-Tab $Sites[$i]; Wait-TabsIdle 25 }
Start-Sleep -Seconds $SettleSeconds
$result.tabs10 = Get-Mem
Write-Host "[$Label] 10 tabs: $($result.tabs10.privateMB) MB private"

# Are background tabs reported hidden to pages (lets Chromium throttle them)?
$vis = @()
foreach ($t in (Get-Targets | Where-Object { $_.type -eq 'page' -and $_.url -notlike '*ui/index.html' })) {
  try { $vis += Invoke-Eval $t.webSocketDebuggerUrl 'document.visibilityState' 5000 } catch { $vis += 'n/a' }
}
$result.tabVisibility = ($vis | Group-Object | ForEach-Object { "$($_.Name)=$($_.Count)" }) -join ', '

# 8. Background CPU with 10 tabs open and the user idle.
$result.idleCpu10TabsPct = Get-CpuPercent $CpuSeconds
Write-Host "[$Label] idle CPU (10 tabs): $($result.idleCpu10TabsPct)% of one core"

if ($SaverWaitSeconds -gt 0) {
  Start-Sleep -Seconds $SaverWaitSeconds
  $result.tabs10AfterSaver = Get-Mem
  $result.idleCpu10TabsAfterSaverPct = Get-CpuPercent $CpuSeconds
  Write-Host "[$Label] 10 tabs after memory saver: $($result.tabs10AfterSaver.privateMB) MB"
}

# 9. Close 9 tabs, measure what is given back.
for ($i = 0; $i -lt 9; $i++) {
  Invoke-Ui "document.querySelectorAll('.tab-close')[document.querySelectorAll('.tab-close').length-1].click()" | Out-Null
  Start-Sleep -Milliseconds 300
}
Start-Sleep -Seconds 10
$result.afterClose = Get-Mem
$result.reclaimedMB = [math]::Round($result.tabs10.privateMB - $result.afterClose.privateMB, 1)
Write-Host "[$Label] after closing 9 tabs: $($result.afterClose.privateMB) MB (reclaimed $($result.reclaimedMB) MB)"

Stop-Kiwi
$json = $result | ConvertTo-Json -Depth 8
if ($Out) { New-Item -ItemType Directory -Force (Split-Path $Out) | Out-Null; $json | Set-Content $Out -Encoding utf8 }
$json
