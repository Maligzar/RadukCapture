<#
.SYNOPSIS
  Collects what RadukCapture wrote over the last night into one zip for Claude.

.DESCRIPTION
  Read-only. It changes nothing on the machine, touches no device, and
  sends nothing anywhere: it copies logs and settings into a staging folder,
  redacts secrets and the site position, and zips the result to the Desktop.
  You then attach the zip to the Claude conversation yourself.

  Collects:
    - raduk_log.txt, raduk_log.prev.txt, and every archived raduk_log_*.txt
      from the window (default: the last 36 hours)
    - logs\  : focus_history.jsonl, validation_*.json, and any other small file
               written in the window
    - data\  : pointing_log.csv, pointing_model.csv, and other small files from the window
    - field-results\, selftest-outbox\, reports\ : the newest folders from the window
    - selftest_* and autorun_* files from the captures folder (no recordings)
    - rig.ini (secrets and site removed), plus the saturn and planet_focus profiles
    - telemetry.db (copied, if it is under 300 MB)
    - the machine: Windows and PowerShell versions, the app's version, USB and
      COM devices, ASCOM drivers, the power plan and USB selective suspend,
      and recent crash entries from Windows' Application log
    - summary.txt: a count of errors, warnings and failures by log tag, with
      the lines for focus, tracking and the self-test pulled out

.PARAMETER Hours
  How far back to collect. Default 36.

.PARAMETER Root
  The RadukCapture data root. Found automatically (rig.ini DataRoot, then
  D:\RadukCapture, then the folder beside the exe) if not given.

.PARAMETER Captures
  The capture folder, if it is not <root>\captures (for example on S:).

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File tools\collect_diagnostics.ps1
.EXAMPLE
  powershell -ExecutionPolicy Bypass -File tools\collect_diagnostics.ps1 -Hours 72 -Captures S:\Captures
#>
[CmdletBinding()]
param(
    [int]$Hours = 36,
    [string]$Root = "",
    [string]$Captures = "",
    [string]$Exe = ""
)

$ErrorActionPreference = "Continue"
$here = if ($PSScriptRoot) { $PSScriptRoot } else { (Get-Location).Path }   # pasted into a console: no script root
$since   = (Get-Date).AddHours(-$Hours)
$stamp   = Get-Date -Format "yyyyMMdd-HHmmss"
$desktop = [Environment]::GetFolderPath("Desktop")
$stage   = Join-Path $env:TEMP "raduk_diag_$stamp"
$zip     = Join-Path $desktop "RadukCapture-diagnostics-$stamp.zip"
$maxFile = 50MB
$skipExt = @(".ser", ".avi", ".fits", ".fit", ".tif", ".tiff", ".png", ".jpg", ".jpeg", ".bmp", ".mp4", ".raw", ".dmp", ".exe", ".dll", ".pdb", ".zip")
New-Item -ItemType Directory -Path $stage -Force | Out-Null
$notes = New-Object System.Collections.Generic.List[string]
function Note([string]$m) { $notes.Add($m); Write-Host "  $m" }

# Copy even a file the running app holds open (the log is open for writing).
function Copy-Shared([string]$src, [string]$dst) {
    try {
        New-Item -ItemType Directory -Path (Split-Path $dst) -Force | Out-Null
        $in  = [System.IO.File]::Open($src, 'Open', 'Read', 'ReadWrite, Delete')
        $out = [System.IO.File]::Create($dst)
        try { $in.CopyTo($out) } finally { $in.Close(); $out.Close() }
        return $true
    } catch { Note "could not copy $src : $($_.Exception.Message)"; return $false }
}

function Copy-Recent([string]$dir, [string]$destSub, [bool]$recurse = $false, [string]$filter = "*") {
    if (-not $dir -or -not (Test-Path $dir)) { return 0 }
    $n = 0
    $items = if ($recurse) { Get-ChildItem -LiteralPath $dir -File -Recurse -Filter $filter -ErrorAction SilentlyContinue }
             else          { Get-ChildItem -LiteralPath $dir -File -Filter $filter -ErrorAction SilentlyContinue }
    foreach ($f in $items) {
        if ($f.LastWriteTime -lt $since) { continue }
        if ($f.Length -gt $maxFile)      { Note "skipped (too large, $([int]($f.Length/1MB)) MB): $($f.FullName)"; continue }
        if ($skipExt -contains $f.Extension.ToLower()) { continue }
        $rel = $f.FullName.Substring($dir.TrimEnd('\').Length).TrimStart('\')
        if (Copy-Shared $f.FullName (Join-Path (Join-Path $stage $destSub) $rel)) { $n++ }
    }
    return $n
}

Write-Host ""
Write-Host "RadukCapture diagnostics: the last $Hours hours (since $($since.ToString('yyyy-MM-dd HH:mm')))"

# -- Find the exe, rig.ini and the data root (core/Paths.h's order) ----------
$proc = Get-Process RadukCapture -ErrorAction SilentlyContinue | Select-Object -First 1
if (-not $Exe -and $proc) { try { $Exe = $proc.Path } catch {} }
if (-not $Exe) {
    $repo = Split-Path $here -Parent
    foreach ($c in @("$repo\build\Release\RadukCapture.exe", "$repo\build\RadukCapture.exe",
                     "D:\RadukCapture\RadukCapture.exe", "$repo\build_emu\Release\RadukCapture.exe")) {
        if (Test-Path $c) { $Exe = $c; break }
    }
}
$exeDir = if ($Exe) { Split-Path $Exe } else { "" }
$rigIni = if ($env:RADUK_RIG_INI) { $env:RADUK_RIG_INI } elseif ($exeDir) { Join-Path $exeDir "rig.ini" } else { "" }

function Ini-Value([string]$path, [string]$key) {
    if (-not $path -or -not (Test-Path $path)) { return "" }
    $m = Select-String -LiteralPath $path -Pattern "^\s*$key\s*=\s*(.*)$" -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($m) { return $m.Matches[0].Groups[1].Value.Trim() } else { return "" }
}

if (-not $Root) {
    $Root = Ini-Value $rigIni "DataRoot"
    if (-not $Root -and (Test-Path "D:\RadukCapture")) { $Root = "D:\RadukCapture" }
    if (-not $Root) { $Root = $exeDir }
}
if (-not $Captures) { $Captures = Join-Path $Root "captures" }
$telDir = Ini-Value $rigIni "TelemetryDir"
if (-not $telDir) { $telDir = Join-Path $Root "telemetry" }

Note "exe:       $(if ($Exe) { $Exe } else { 'NOT FOUND (pass -Exe)' })"
Note "app running: $([bool]$proc)"
Note "rig.ini:   $rigIni (exists: $(Test-Path $rigIni))"
Note "data root: $Root (exists: $(Test-Path $Root))"
Note "captures:  $Captures (exists: $(Test-Path $Captures))"

# -- Logs -----------------------------------------------------------------
Write-Host "Collecting logs..."
$logDirs = @($Root, $exeDir, (Join-Path $Root "logs")) | Where-Object { $_ -and (Test-Path $_) } | Select-Object -Unique
foreach ($d in $logDirs) {
    foreach ($name in @("raduk_log.txt", "raduk_log.prev.txt")) {
        $p = Join-Path $d $name
        if (Test-Path $p) { [void](Copy-Shared $p (Join-Path $stage "log\$(Split-Path $d -Leaf)_$name")) }
    }
}
# The dated history (core/LogArchive.h), wherever it is kept under the root or exe folder.
foreach ($d in @($Root, $exeDir) | Where-Object { $_ -and (Test-Path $_) } | Select-Object -Unique) {
    Get-ChildItem -LiteralPath $d -Recurse -Depth 3 -Filter "raduk_log_*.txt" -File -ErrorAction SilentlyContinue |
        Where-Object { $_.LastWriteTime -ge $since } |
        ForEach-Object { [void](Copy-Shared $_.FullName (Join-Path $stage "log\history\$($_.Name)")) }
}
Note "logs\:  $(Copy-Recent (Join-Path $Root 'logs') 'logs') file(s)"
$fh = Join-Path $Root "logs\focus_history.jsonl"
if ((Test-Path $fh) -and -not (Test-Path (Join-Path $stage "logs\focus_history.jsonl"))) {
    [void](Copy-Shared $fh (Join-Path $stage "logs\focus_history.jsonl"))   # the whole history, not just the window
}
Note "data\:  $(Copy-Recent (Join-Path $Root 'data') 'data') file(s)"
foreach ($n in @("pointing_log.csv", "pointing_model.csv")) {
    $p = Join-Path $Root "data\$n"
    if ((Test-Path $p) -and -not (Test-Path (Join-Path $stage "data\$n"))) { [void](Copy-Shared $p (Join-Path $stage "data\$n")) }
}
foreach ($sub in @("field-results", "selftest-outbox", "reports")) {
    Note "$sub\: $(Copy-Recent (Join-Path $Root $sub) $sub $true) file(s)"
}
$capN = 0
foreach ($pat in @("selftest_*", "autorun_*")) { $capN += Copy-Recent $Captures "captures" $false $pat }
Note "captures (selftest_*, autorun_*): $capN file(s); no recordings"

# -- Settings, redacted ---------------------------------------------------
Write-Host "Collecting settings..."
# Whole key names or suffixes only: a bare "lat" would also hide PlateScaleArcsecPx.
$redact = '(?i)^(\s*([A-Za-z]*(Token|Secret|Password|ApiKey|Url)|Site|SiteLat\w*|SiteLon\w*|SiteElev\w*|Lat\w*|Lon\w*|Latitude|Longitude|Elevation|Altitude[Mm])\s*=).*$'
if ($rigIni -and (Test-Path $rigIni)) {
    (Get-Content -LiteralPath $rigIni) -replace $redact, '$1<redacted>' |
        Set-Content -LiteralPath (Join-Path $stage "rig.ini.redacted.txt") -Encoding UTF8
}
foreach ($pd in @((Join-Path $Root "profiles"), (Join-Path $exeDir "profiles"))) {
    foreach ($n in @("saturn.ini", "planet_focus.ini")) {
        $p = Join-Path $pd $n
        if (Test-Path $p) { [void](Copy-Shared $p (Join-Path $stage "profiles\$n")) }
    }
}
foreach ($n in @("dock.ini", "layout.ini")) {
    foreach ($d in @($exeDir, $Root)) { if ($d) { $p = Join-Path $d $n; if (Test-Path $p) { [void](Copy-Shared $p (Join-Path $stage "settings\$n")); break } } }
}
$tdb = Join-Path $telDir "telemetry.db"
if (Test-Path $tdb) {
    $len = (Get-Item $tdb).Length
    if ($len -lt 300MB) { [void](Copy-Shared $tdb (Join-Path $stage "telemetry\telemetry.db")); Note "telemetry.db: $([int]($len/1MB)) MB" }
    else { Note "telemetry.db skipped: $([int]($len/1MB)) MB" }
}

# -- The machine ----------------------------------------------------------
Write-Host "Collecting machine information..."
$sys = New-Object System.Text.StringBuilder
function S([string]$t) { [void]$sys.AppendLine($t) }
S "Collected: $(Get-Date -Format o)"
S "Windows:   $((Get-CimInstance Win32_OperatingSystem).Caption) $((Get-CimInstance Win32_OperatingSystem).Version)"
S "PowerShell: $($PSVersionTable.PSVersion)"
if ($Exe -and (Test-Path $Exe)) {
    $vi = (Get-Item $Exe).VersionInfo
    S "App:       $Exe  file $($vi.FileVersion) product $($vi.ProductVersion)  built $((Get-Item $Exe).LastWriteTime)"
}
if ($proc) { S "Running since $($proc.StartTime), working set $([int]($proc.WorkingSet64/1MB)) MB" }
$repo = Split-Path $here -Parent
if (Test-Path (Join-Path $repo ".git")) {
    try { S "Repo:      $(git -C $repo rev-parse --abbrev-ref HEAD) @ $(git -C $repo log -1 --format='%h %s')" } catch {}
}
S ""
S "== Devices (camera, focuser, mount, serial, USB) =="
try {
    Get-PnpDevice -PresentOnly -ErrorAction Stop |
        Where-Object { $_.Class -in @("Camera", "Image", "Ports", "USB", "HIDClass") -or $_.FriendlyName -match "ZWO|ASI|Celestron|NexStar|Focus|Serial|FTDI|Prolific|CH340|Silicon Labs|EAF|PegasusAstro" } |
        Sort-Object Class, FriendlyName |
        ForEach-Object { S ("{0,-10} {1,-6} {2}  [{3}]" -f $_.Class, $_.Status, $_.FriendlyName, $_.InstanceId) }
} catch { S "Get-PnpDevice failed: $($_.Exception.Message)" }
S ""
S "== COM ports =="
try { [System.IO.Ports.SerialPort]::GetPortNames() | ForEach-Object { S $_ } } catch {}
S ""
S "== ASCOM drivers =="
foreach ($k in @("HKLM:\SOFTWARE\WOW6432Node\ASCOM\Focuser Drivers", "HKLM:\SOFTWARE\WOW6432Node\ASCOM\Telescope Drivers", "HKLM:\SOFTWARE\WOW6432Node\ASCOM\Camera Drivers")) {
    if (Test-Path $k) { Get-ChildItem $k | ForEach-Object { S "$(Split-Path $k -Leaf): $($_.PSChildName)  $((Get-ItemProperty $_.PSPath).'(default)')" } }
}
S ""
S "== Power =="
try { S (powercfg /getactivescheme | Out-String).Trim() } catch {}
try {
    $q = powercfg /query SCHEME_CURRENT 2a737441-1930-4402-8d77-b2bebba308a3 48e6b7a6-50f5-4782-a5d4-53bb8f07e226 2>$null | Out-String
    S "USB selective suspend: $(if ($q -match 'Current AC Power Setting Index:\s*0x0+1') { 'ENABLED on AC' } elseif ($q -match 'Current AC Power Setting Index:\s*0x0+0') { 'disabled on AC' } else { 'unknown' })"
} catch {}
S ""
S "== Application crashes and hangs (window) =="
try {
    Get-WinEvent -FilterHashtable @{ LogName = "Application"; StartTime = $since; Id = @(1000, 1001, 1002) } -ErrorAction Stop |
        Where-Object { $_.Message -match "RadukCapture" } |
        ForEach-Object { S "$($_.TimeCreated)  id $($_.Id)  $(($_.Message -split "`n")[0..3] -join ' | ')" }
} catch { S "(none, or not readable)" }
$sys.ToString() | Set-Content -LiteralPath (Join-Path $stage "machine.txt") -Encoding UTF8

# -- summary.txt: what the logs say, at a glance --------------------------
Write-Host "Summarising..."
$logFiles = Get-ChildItem -LiteralPath (Join-Path $stage "log") -Recurse -File -ErrorAction SilentlyContinue
$sum = New-Object System.Text.StringBuilder
function U([string]$t) { [void]$sum.AppendLine($t) }
U "RadukCapture diagnostics $stamp, last $Hours h"
U ""
U "== Collection notes =="
$notes | ForEach-Object { U $_ }
U ""
if ($logFiles) {
    $bad = '(?i)\b(error|fail(ed|s|ure)?|refused|timed? ?out|timeout|stuck|lost|abort(ed)?|not found|warn(ing)?|exception|crash)\b'
    $lines = foreach ($f in $logFiles) { Get-Content -LiteralPath $f.FullName -ErrorAction SilentlyContinue | ForEach-Object { "$($f.Name): $_" } }
    $badLines = $lines | Where-Object { $_ -match $bad }
    U "== Problem lines by tag (error, fail, refused, timeout, stuck, lost, abort, warn) =="
    $badLines | ForEach-Object { if ($_ -match '\[([A-Z0-9_-]+)\]') { $Matches[1] } else { "(untagged)" } } |
        Group-Object | Sort-Object Count -Descending | ForEach-Object { U ("{0,6}  {1}" -f $_.Count, $_.Name) }
    $sections = [ordered]@{
        "FOCUSER (buttons, moves, autofocus)" = '\[(FOCUS|AF|FOCUSHIST|HW)\]|focuser|EAF'
        "TRACKING (lock, guide, calibration, GoTo, pointing)" = '\[(ACQ|GUIDE|CAL|GOTO|SLEW|POINT|ALIGN|RECENTRE|CORDWRAP|SAFETY|FOLLOW)\]|LOCATE'
        "SELF-TEST and SKY RUN" = '\[(SKYRUN|SELFTEST|CHECK|READY|REPORT)\]|self-test|selftest'
    }
    foreach ($k in $sections.Keys) {
        $sel = $lines | Where-Object { $_ -match $sections[$k] }
        $selBad = $sel | Where-Object { $_ -match $bad }
        U ""
        U "== $k : $(@($sel).Count) lines, $(@($selBad).Count) problem lines; the last 150 problem lines =="
        $selBad | Select-Object -Last 150 | ForEach-Object { U $_ }
    }
    U ""
    U "== The last 200 problem lines, any tag =="
    $badLines | Select-Object -Last 200 | ForEach-Object { U $_ }
} else {
    U "NO LOG FILES FOUND. Pass -Root <data root> or -Exe <path to RadukCapture.exe>."
}
$sum.ToString() | Set-Content -LiteralPath (Join-Path $stage "summary.txt") -Encoding UTF8

# -- Zip ------------------------------------------------------------------
if (Test-Path $zip) { Remove-Item $zip -Force }
Compress-Archive -Path (Join-Path $stage "*") -DestinationPath $zip -CompressionLevel Optimal
$mb = [math]::Round((Get-Item $zip).Length / 1MB, 1)
Remove-Item $stage -Recurse -Force -ErrorAction SilentlyContinue
Write-Host ""
Write-Host "Done: $zip ($mb MB)" -ForegroundColor Green
Write-Host "Attach that zip to the Claude conversation. Nothing was sent anywhere."
if ($mb -gt 30) { Write-Host "It is large; run again with -Hours 12 to cut it down." -ForegroundColor Yellow }
