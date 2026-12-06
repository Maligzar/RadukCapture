<#
.SYNOPSIS
  Sky proof: walk through the basic functions under the sky and judge each
  one from what the app writes to its log.

.DESCRIPTION
  Read-only. It never talks to the camera, focuser or mount, never edits
  rig.ini, and never starts or stops the app. You press the buttons in
  RadukCapture; this script marks the log before each step, then reads only
  the lines written since and says PASS, FAIL, WARN or NO EVIDENCE, quoting
  the lines it judged by. Where the log cannot see something (is the planet
  still in the frame?) it asks you, and the report says that answer came
  from your eye.

  Proven here (basic functions):
    1  Startup: real camera, focuser and mount; hand control aligned;
       the startup watchdog; camera frame drops
    2  Tracking is on
    3  GoTo the target
    4  Tracking holds, hands off (the number one item)
    5  Focuser moves both ways and arrives
    6  A recording is written whole (SER size checked against its header)
    7  STOP (only with -IncludeStop: STOP turns tracking off today)

  Still being developed (evidence is collected and printed, NOT scored):
    autofocus, auto-exposure, the focus / sharpness score, the seeing
    readout, PLANET LOCK guiding, the pointing model, the Re-check button,
    the sky self-test.

.PARAMETER Target
  The GoTo target name as the app logs it. Default Jupiter.

.PARAMETER HoldMinutes
  How long the hands-off tracking test watches. Default 3.

.PARAMETER Review
  No prompts: judge the whole current log as it stands (after the fact).

.PARAMETER IncludeStop
  Also test the STOP button. STOP turns tracking off and the app does not
  turn it back on yet (being fixed), so this is off by default.

.PARAMETER Log
  The raduk_log.txt to read. Found automatically when left out.

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File .\sky_proof.ps1
  powershell -ExecutionPolicy Bypass -File .\sky_proof.ps1 -Review
#>
param(
    [string]$Target = "Jupiter",
    [int]$HoldMinutes = 3,
    [switch]$Review,
    [switch]$IncludeStop,
    [string]$Log = ""
)

$ErrorActionPreference = "Stop"
$here = if ($PSScriptRoot) { $PSScriptRoot } else { (Get-Location).Path }

# ---- Find the live log (same places collect_diagnostics.ps1 looks) -------
function Ini-Value([string]$path, [string]$key) {
    if (-not $path -or -not (Test-Path $path)) { return "" }
    $m = Select-String -LiteralPath $path -Pattern "^\s*$key\s*=\s*(.*)$" -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($m) { return $m.Matches[0].Groups[1].Value.Trim() } else { return "" }
}

if (-not $Log) {
    $dirs = New-Object System.Collections.Generic.List[string]
    $proc = Get-Process RadukCapture -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($proc) { try { $dirs.Add((Split-Path $proc.Path)) } catch {} }
    $repo = Split-Path $here -Parent
    foreach ($d in @("$repo\build\Release", "$repo\build", "D:\RadukCapture\build\Release", "D:\RadukCapture", $here)) { $dirs.Add($d) }
    foreach ($d in @($dirs)) {
        $root = Ini-Value (Join-Path $d "rig.ini") "DataRoot"
        if ($root) { $dirs.Add($root); $dirs.Add((Join-Path $root "logs")) }
    }
    $cands = foreach ($d in ($dirs | Where-Object { $_ -and (Test-Path $_) } | Select-Object -Unique)) {
        $p = Join-Path $d "raduk_log.txt"; if (Test-Path $p) { Get-Item $p }
    }
    $best = $cands | Sort-Object LastWriteTime -Descending | Select-Object -First 1
    if (-not $best) { Write-Host "Could not find raduk_log.txt. Run again with -Log <path to raduk_log.txt>." -ForegroundColor Red; exit 1 }
    $Log = $best.FullName
}

# ---- Reading the log while the app has it open --------------------------
function Get-LogLength {
    try { return (New-Object System.IO.FileInfo $Log).Length } catch { return 0 }
}
function Read-LogFrom([long]$offset) {
    $fs = [System.IO.File]::Open($Log, 'Open', 'Read', 'ReadWrite, Delete')
    try {
        if ($fs.Length -lt $offset) { $offset = 0; Write-Host "  (the log restarted: the app was restarted; reading the new log from the top)" -ForegroundColor Yellow }
        [void]$fs.Seek($offset, 'Begin')
        $sr = New-Object System.IO.StreamReader($fs, [System.Text.Encoding]::UTF8)
        $text = $sr.ReadToEnd()
    } finally { $fs.Close() }
    return ,($text -split "`r?`n" | Where-Object { $_ -ne "" })
}

# ---- Results ------------------------------------------------------------
$results = New-Object System.Collections.Generic.List[object]
function Add-Result([string]$name, [string]$verdict, [string]$detail, $evidence) {
    $ev = @($evidence | Where-Object { $_ } | Select-Object -Last 8)
    $results.Add([pscustomobject]@{ Name = $name; Verdict = $verdict; Detail = $detail; Evidence = $ev })
    $color = switch ($verdict) { "PASS" { "Green" } "FAIL" { "Red" } "WARN" { "Yellow" } "KNOWN ISSUE" { "Yellow" } "IN DEVELOPMENT" { "Cyan" } default { "Gray" } }
    Write-Host ("  {0,-15} {1}: {2}" -f $verdict, $name, $detail) -ForegroundColor $color
    foreach ($e in ($ev | Select-Object -Last 3)) { Write-Host "                  | $e" -ForegroundColor DarkGray }
}
function Grep($lines, [string]$pattern) { return @($lines | Where-Object { $_ -match $pattern }) }
function Last($lines, [string]$pattern) { return (Grep $lines $pattern | Select-Object -Last 1) }

function Ask-YesNo([string]$q) {
    if ($Review) { return $null }
    while ($true) {
        $a = Read-Host "  $q [y/n, or Enter to skip]"
        if ($a -match '^[yY]') { return $true }
        if ($a -match '^[nN]') { return $false }
        if ($a -eq "") { return $null }
    }
}
# Marks the log, shows what to do, waits for Enter. Returns the lines written
# since the mark, or $null if the step was skipped.
function Do-Step([string]$title, [string[]]$todo) {
    Write-Host ""
    Write-Host "== $title" -ForegroundColor White
    if ($Review) { return $script:all }
    $mark = Get-LogLength
    foreach ($t in $todo) { Write-Host "   $t" }
    $a = Read-Host "   Press Enter when done (s to skip)"
    if ($a -match '^[sS]') { Add-Result $title "SKIPPED" "skipped by you" @(); return $null }
    return Read-LogFrom $mark
}
# Waits up to $sec for a pattern to appear after a mark, then returns the lines.
function Wait-For([long]$mark, [string]$pattern, [int]$sec) {
    $t0 = Get-Date
    while (((Get-Date) - $t0).TotalSeconds -lt $sec) {
        $l = Read-LogFrom $mark
        if (Grep $l $pattern) { return $l }
        Start-Sleep -Milliseconds 500
    }
    return (Read-LogFrom $mark)
}

$script:all = Read-LogFrom 0
$stamp = Get-Date -Format "yyyyMMdd-HHmmss"
Write-Host ""
Write-Host "RadukCapture sky proof, $stamp" -ForegroundColor White
Write-Host "  log: $Log ($([int]((Get-LogLength)/1KB)) KB, $($script:all.Count) lines since the app started)"
Write-Host "  target: $Target   mode: $(if ($Review) { 'review the log as it is' } else { 'guided, live' })"
Write-Host "  This script only reads the log. It does not move anything."
Write-Host "  If a GoTo message tells you to power-cycle the mount: DO NOT. That advice is wrong and is being fixed." -ForegroundColor Yellow

# =========================================================================
# 1  Startup (this run of the app)
# =========================================================================
Write-Host ""
Write-Host "== 1  Startup (since the app started)" -ForegroundColor White
$all = $script:all

$ln = Last $all '\[INIT\] Camera: '
if (-not $ln) { Add-Result "Camera" "NO EVIDENCE" "no [INIT] Camera line" @() }
elseif ($ln -match '\[EMU\]') { Add-Result "Camera" "FAIL" "the emulated camera is running, not the ASI678MC (emulator build?)" @($ln) }
else { Add-Result "Camera" "PASS" "real camera opened" @($ln, (Last $all '\[INIT\] Identity \(C\)')) }

$ln = Last $all '\[INIT\] EAF '
if (-not $ln) { Add-Result "Focuser (EAF)" "NO EVIDENCE" "no [INIT] EAF line" @() }
elseif ($ln -match 'emulated') { Add-Result "Focuser (EAF)" "FAIL" "emulated focuser" @($ln) }
elseif ($ln -match 'EAF OK') { Add-Result "Focuser (EAF)" "PASS" "real EAF opened" @($ln, (Last $all '\[EAFFocuser\] position NOT TRUSTED')) }
else { Add-Result "Focuser (EAF)" "WARN" "EAF line is not 'OK'" @($ln) }

$ln = Last $all '\[INIT\] Mount: '
if (-not $ln) { Add-Result "Mount link" "NO EVIDENCE" "no [INIT] Mount line" @() }
elseif ($ln -match 'emulated') { Add-Result "Mount link" "FAIL" "emulated mount" @($ln) }
else { Add-Result "Mount link" "PASS" "NexStar connected" @($ln, (Last $all 'NexStarMount\] Connected on')) }

$ln = Last $all 'NexStarMount\] Mount reports (NOT )?ALIGNED'
if (-not $ln) { Add-Result "Hand control aligned" "NO EVIDENCE" "the mount's alignment was not logged" @() }
elseif ($ln -match 'NOT aligned') {
    # The app reads alignment at connect only into the log; a Quick Align done
    # on the hand control afterwards is not logged, so ask.
    $y = Ask-YesNo "At connect the hand control was NOT aligned. Have you done Quick Align on the hand control since?"
    if ($y -eq $true) { Add-Result "Hand control aligned" "PASS" "not aligned at connect; Quick Align done since, by your word (the log cannot see it)" @($ln) }
    else { Add-Result "Hand control aligned" "FAIL" "the hand control is not aligned: Quick Align on the hand control before GoTo" @($ln) }
}
else { Add-Result "Hand control aligned" "PASS" "the hand control reported aligned at connect" @($ln) }

$wd = Grep $all 'WATCHDOG FIRED|EMERGENCY STOP'
if ($wd.Count -eq 0) { Add-Result "Startup watchdog" "PASS" "no watchdog emergency stop this run" @() }
else { Add-Result "Startup watchdog" "KNOWN ISSUE" "$($wd.Count) watchdog/emergency-stop line(s): the startup freeze trips it and tracking is left off (fix 4, in progress). Step 2 checks tracking." $wd }

# =========================================================================
# 2  Tracking is on
# =========================================================================
$trackOn  = 'Tracking ALT-AZ confirmed|Tracking ALT-AZ:? ?ACKed|tracking ALT-AZ re-asserted|hand control tracking restored|sync=ok tracking=ALT-AZ'
# PLANET LOCK turns the hand control's tracking off on purpose and drives the
# axes itself, then logs "hand control tracking restored" when it lets go. So
# "Tracking OFF requested" during the lock, and "not re-asserted" followed by
# a restore, are not tracking failures. Returns the final state (on, off,
# app = PLANET LOCK driving, unknown), the line that decided it, and every
# real tracking-off event.
function Tracking-State($lines) {
    $st = "unknown"; $why = $null; $ev = New-Object System.Collections.Generic.List[string]
    $lock = $false; $pend = $null; $n = 0
    foreach ($x in $lines) {
        if ($null -ne $pend) { $n--; if ($n -le 0) { $st = "off"; $why = $pend; $ev.Add($pend); $pend = $null } }
        if ($x -match 'Stage -> (CALIBRATING|CENTERING|LOCKED)') { $lock = $true }
        elseif ($x -match 'Stage -> (OFF|SEARCHING)|Reset -> OFF') {
            if ($lock -and $st -eq "app" -and $null -eq $pend) { $pend = $x; $n = 40 }
            $lock = $false
        }
        if ($x -match 'EMERGENCY STOP|Emergency stop sent|mount reports OFF : NOT RUNNING') { $pend = $null; $st = "off"; $why = $x; $ev.Add($x) }
        elseif ($x -match 'Tracking OFF requested') { if ($lock) { $st = "app"; $why = $x } else { $st = "off"; $why = $x; $ev.Add($x) } }
        elseif ($x -match 'not re-asserted') { if ($null -eq $pend) { $pend = $x; $n = 40 } }
        elseif ($x -match $trackOn) { $st = "on"; $why = $x; $pend = $null }
    }
    if ($null -ne $pend) { $st = "off"; $why = $pend; $ev.Add($pend) }
    return @($st, $why, $ev.ToArray())
}
$l = Do-Step "2  Tracking is on" @(
    "Make sure the mount is tracking (Alt-Az). If you just started the app, turn tracking on",
    "from the mount panel or the hand control (Menu > Tracking > Mode > Alt-Az).")
if ($l) {
    $st = Tracking-State (Read-LogFrom 0)
    switch ($st[0]) {
        "on"  { Add-Result "Tracking on" "PASS" "the last tracking event in the log says ON" @($st[1]) }
        "app" { Add-Result "Tracking on" "PASS" "PLANET LOCK is driving the axes (the hand control's tracking is off on purpose)" @($st[1]) }
        "off" {
            # Tracking turned on at the hand control is not logged, so ask.
            $y = Ask-YesNo "The log says tracking last went OFF. Did you turn it on at the hand control after that?"
            if ($y -eq $true) { Add-Result "Tracking on" "PASS" "turned on at the hand control after the last OFF, by your word (the log cannot see it)" @($st[1]) }
            else { Add-Result "Tracking on" "FAIL" "the last tracking event says OFF: turn tracking on before going further" @($st[1]) }
        }
        default {
            $y = Ask-YesNo "The log has no tracking event yet. Does the hand control show tracking Alt-Az?"
            if ($y -eq $true) { Add-Result "Tracking on" "PASS" "by your eye (hand control); nothing in the log" @() }
            elseif ($y -eq $false) { Add-Result "Tracking on" "FAIL" "by your eye: tracking is off" @() }
            else { Add-Result "Tracking on" "NO EVIDENCE" "no tracking event in the log" @() }
        }
    }
}

# =========================================================================
# 3  GoTo the target
# =========================================================================
$l = Do-Step "3  GoTo $Target" @(
    "GoTo $Target (GoTo panel or the sky map). Wait until the slew ends and acquisition starts.",
    "If it is not in the frame, use LOCATE. Do not power-cycle the mount.")
if ($l) {
    $tq = [regex]::Escape($Target)
    $done = Last $l "Slew to '$tq' complete"
    $miss = Last $l "GoTo to $tq finished, but it is not in the frame"
    $sun  = Last $l '\[SUNGUARD\].*refus'
    $arr  = Last $l "\[POINT\] arrive $tq"
    $acq  = Last $l 'Auto-acquire: centroid stable|Auto-acquire complete - LOCKED|\[LOCATE\].*found'
    $mountOff = ""
    if ($arr -and $arr -match '\(([\d.]+) deg\)') { $mountOff = " (the mount reports itself $($Matches[1]) deg from where the app aimed; that is the mount's own count, not the sky)" }
    if ($sun) { Add-Result "GoTo $Target" "FAIL" "refused by the Sun guard" @($sun) }
    elseif (-not $done) { Add-Result "GoTo $Target" "NO EVIDENCE" "no 'Slew to $Target complete' line since the mark" @(Grep $l '\[GOTO\]|\[SKYMAP\] GoTo') }
    else {
        $y = Ask-YesNo "Is $Target in the frame (after LOCATE if you used it)?"
        if ($miss -and $y -ne $true) { Add-Result "GoTo $Target" "FAIL" "the slew finished but $Target was not in the frame$mountOff" @($done, $miss, $arr) }
        elseif ($y -eq $false) { Add-Result "GoTo $Target" "FAIL" "by your eye: not in the frame$mountOff" @($done, $arr) }
        elseif ($acq -or $y -eq $true) {
            $how = if ($miss) { "in the frame after LOCATE (the GoTo itself missed)" } elseif ($acq) { "slew finished and the planet was found in the frame" } else { "slew finished; in the frame by your eye" }
            $v = if ($miss) { "WARN" } else { "PASS" }
            Add-Result "GoTo $Target" $v "$how$mountOff" @($done, $miss, $acq, $arr)
        }
        else { Add-Result "GoTo $Target" "WARN" "slew finished; nothing says whether it is in the frame$mountOff" @($done, $arr) }
    }
}

# =========================================================================
# 4  Tracking holds, hands off
# =========================================================================
Write-Host ""
Write-Host "== 4  Tracking holds, hands off for $HoldMinutes min" -ForegroundColor White
$holdLines = $null
if ($Review) { $holdLines = $script:all }
else {
    Write-Host "   Put $Target near the centre. PLANET LOCK on or off, your choice (say which below)."
    Write-Host "   Then do not touch the app, the hand control or the tube until the countdown ends."
    $a = Read-Host "   Press Enter to start the countdown (s to skip)"
    if ($a -match '^[sS]') { Add-Result "Tracking holds" "SKIPPED" "skipped by you" @() }
    else {
        $mark = Get-LogLength
        $end = (Get-Date).AddMinutes($HoldMinutes)
        while ((Get-Date) -lt $end) {
            $left = [int]($end - (Get-Date)).TotalSeconds
            $nl = Read-LogFrom $mark
            $bad = @((Tracking-State $nl)[2]) + @(Grep $nl 'Guiding abandoned|WATCHDOG FIRED')
            $g = Last $nl '\[GUIDE\] LOCKED err'
            $gs = if ($g -and $g -match 'err ([\d.]+)"') { "  lock err $($Matches[1])`"" } else { "" }
            Write-Host ("`r   {0,3} s left, {1} problem line(s){2}        " -f $left, $bad.Count, $gs) -NoNewline
            Start-Sleep -Seconds 2
        }
        Write-Host ""
        $holdLines = Read-LogFrom $mark
    }
}
if ($holdLines) {
    # Judge with the whole log so the lock's state at the start of the watch is known.
    $inWin = New-Object 'System.Collections.Generic.HashSet[string]'
    foreach ($x in $holdLines) { [void]$inWin.Add($x) }
    $fails = @(@((Tracking-State (Read-LogFrom 0))[2]) | Where-Object { $inWin.Contains($_) }) + @(Grep $holdLines 'WATCHDOG FIRED')
    $aband = Grep $holdLines 'Guiding abandoned'
    $lost  = Grep $holdLines 'Centroid lost'
    $errs  = @(Grep $holdLines '\[GUIDE\] LOCKED err' | ForEach-Object { if ($_ -match 'err ([\d.]+)"') { [double]$Matches[1] } })
    $lockTxt = ""
    if ($errs.Count -gt 0) {
        $s = @($errs | Sort-Object)
        $med = $s[[int]($s.Count / 2)]; $max = $s[-1]
        $lockTxt = "; PLANET LOCK err median $([math]::Round($med,1))`", worst $([math]::Round($max,1))`" over $($errs.Count) samples (the frame is about 780`" x 440`")"
    }
    $y = if ($Review) { $null } else { Ask-YesNo "Was $Target in the frame the whole $HoldMinutes min?" }
    if ($fails.Count -gt 0) { Add-Result "Tracking holds" "FAIL" "tracking went off during the watch$lockTxt" $fails }
    elseif ($y -eq $false) { Add-Result "Tracking holds" "FAIL" "by your eye: it left the frame$lockTxt" (@($aband) + @($lost)) }
    elseif ($aband.Count -gt 0) { Add-Result "Tracking holds" "WARN" "the mount kept tracking, but PLANET LOCK gave up $($aband.Count) time(s) (lock is in development)$lockTxt" $aband }
    elseif ($y -eq $true) { Add-Result "Tracking holds" "PASS" "no tracking-off event, and in the frame throughout by your eye$lockTxt" ($lost) }
    else { Add-Result "Tracking holds" "WARN" "no tracking-off event in the log, but nobody confirmed it stayed in the frame$lockTxt" ($lost) }
}

# =========================================================================
# 5  Focuser moves both ways and arrives
# =========================================================================
$l = Do-Step "5  Focuser" @(
    "Pick a step of 1000 or less. Press focuser OUT, IN, OUT, IN. Before each press, wait",
    "until the focuser position on the panel stops changing (an inward move overshoots and",
    "comes back). Same size both ways puts you back where you started, focus kept.")
if ($l) {
    # Walk the lines in order. The app logs "from" only when it sees the motor
    # idle, and "added to the move in flight" when a press lands mid-move. So a
    # "from" press at a position other than the last target means the motor
    # stopped before arriving. Any other focuser move in between (autofocus, a
    # GO TO) makes that pair uncheckable.
    $steps = @(); $arrived = 0; $short = @(); $early = @(); $prevTo = $null; $prevLine = ""
    foreach ($x in $l) {
        if ($x -match '\[EAFFocuser\] hand step ([+-]\d+): at (\d+), (.*?)(\d+) -> (\d+)') {
            $d = [int]$Matches[1]; $at = [long]$Matches[2]; $to = [long]$Matches[5]; $how = $Matches[3]
            $added = $how.Contains("in flight")
            $steps += [pscustomobject]@{ D = $d; Line = $x }
            if ($null -ne $prevTo) {
                if ($added) { $early += "$x  (pressed before the last move finished)" }
                elseif ($at -eq $prevTo) { $arrived++ }
                else { $short += "$prevLine"; $short += "$x  <- motor idle at $at, $($at - $prevTo) steps from the target $prevTo" }
            }
            $prevTo = $to; $prevLine = $x
        }
        elseif ($x -match '\[EAFFocuser\] move to|\[AF\] |\[FOCUS\] .*GO TO') { $prevTo = $null }
    }
    $bad = Grep $l '\[EAFFocuser\] .*(refused|failed|dropped|NOT TRUSTED)'
    $ups = @($steps | Where-Object { $_.D -gt 0 }).Count; $downs = @($steps | Where-Object { $_.D -lt 0 }).Count
    if ($bad.Count -gt 0) { Add-Result "Focuser moves" "FAIL" "the focuser refused or failed a move" (@($bad) + @($short)) }
    elseif ($steps.Count -lt 2) { Add-Result "Focuser moves" "NO EVIDENCE" "fewer than two hand steps logged since the mark" (Grep $l '\[EAFFocuser\]|\[FOCUS\]') }
    elseif ($ups -eq 0 -or $downs -eq 0) { Add-Result "Focuser moves" "WARN" "only one direction was pressed ($ups out, $downs in)" ($steps | ForEach-Object { $_.Line }) }
    elseif ($short.Count -gt 0) { Add-Result "Focuser moves" "FAIL" "$($short.Count / 2) move(s) not at their target when the app saw the motor idle: stopped short, or the app cannot see it moving ($arrived arrived)" $short }
    elseif ($arrived -eq 0) { Add-Result "Focuser moves" "NO EVIDENCE" "every press landed mid-move, so no arrival could be checked: wait for each move to finish" $early }
    elseif ($early.Count -gt 0) { Add-Result "Focuser moves" "PASS" "$arrived move(s) arrived exactly; $($early.Count) press(es) landed mid-move and were not judged" ($steps | ForEach-Object { $_.Line }) }
    else { Add-Result "Focuser moves" "PASS" "$ups out, $downs in; every checkable move ($arrived) arrived exactly where it was sent" ($steps | ForEach-Object { $_.Line }) }
}

# =========================================================================
# 6  A recording is written whole
# =========================================================================
Write-Host ""
Write-Host "== 6  Recording (SER)" -ForegroundColor White
$recLines = $null
if ($Review) { $recLines = $script:all }
else {
    Write-Host "   Press RECORD, let it run about 30 s, then stop it the normal way. Format SER."
    $mark = Get-LogLength
    $a = Read-Host "   Press Enter after you stopped it (s to skip)"
    if ($a -match '^[sS]') { Add-Result "Recording" "SKIPPED" "skipped by you" @() }
    else { Write-Host "   waiting for the file to close..."; $recLines = Wait-For $mark 'SERWriter\] Closed|Recording stopped|flush finished' 90 }
}
if ($recLines) {
    $op = Last $recLines '\[SERWriter\] Opened: '
    $cl = Last $recLines '\[SERWriter\] Closed: '
    $st = Last $recLines '\[CaptureManager\] Recording stopped: '
    $err = Grep $recLines 'SERWriter\] (Failed|Write error)|Write buffer allocation FAILED'
    if ($err.Count -gt 0) { Add-Result "Recording" "FAIL" "the writer reported an error" (@($err) + @($st)) }
    elseif (-not $st) { Add-Result "Recording" "NO EVIDENCE" "no 'Recording stopped' line" (Grep $recLines '\[REC\]|\[CAPTURE\]') }
    else {
        $frames = 0; $drops = 0; $secs = 0.0
        if ($st -match 'stopped: (\d+) frames\s+(\d+) drops\s+([\d.]+) MB\s+([\d.]+)s') { $frames = [long]$Matches[1]; $drops = [long]$Matches[2]; $secs = [double]$Matches[4] }
        $fps = if ($secs -gt 0) { [math]::Round($frames / $secs, 1) } else { 0 }
        $fileTxt = ""; $fileOk = $null
        if ($op -and $op -match 'Opened: (.+?)\s+(\d+)x(\d+)\s+(\d+)-bit' ) {
            $path = $Matches[1]; $w = [long]$Matches[2]; $h = [long]$Matches[3]; $bpp = if ([int]$Matches[4] -gt 8) { 2 } else { 1 }
            if (Test-Path -LiteralPath $path) {
                $size = (Get-Item -LiteralPath $path).Length
                $f = $frames
                if ($cl -and $cl -match '\s(\d+) frames') { $f = [long]$Matches[1] }
                $expect = 178 + $f * $w * $h * $bpp
                $fileOk = ($size -eq $expect -or $size -eq $expect + 8 * $f -or $size -eq 178 + 3 * $f * $w * $h * $bpp + 8 * $f)
                $fileTxt = "; file $([math]::Round($size/1MB,1)) MB " + $(if ($fileOk) { "matches its $f frames at ${w}x${h}" } else { "does NOT match $f frames at ${w}x${h} (expected $expect bytes plus timestamps)" })
            } else { $fileTxt = "; file not found at $path" ; $fileOk = $false }
        }
        if ($frames -le 0) { Add-Result "Recording" "FAIL" "0 frames kept" @($op, $st) }
        elseif ($fileOk -eq $false) { Add-Result "Recording" "FAIL" "$frames frames at $fps fps$fileTxt" @($op, $cl, $st) }
        elseif ($drops -gt 0) { Add-Result "Recording" "WARN" "$frames frames at $fps fps, $drops dropped$fileTxt" @($op, $cl, $st) }
        else { Add-Result "Recording" "PASS" "$frames frames at $fps fps, 0 dropped$fileTxt" @($op, $cl, $st, (Last $recLines '\[REC\] flush finished')) }
    }
}

# =========================================================================
# 7  STOP (optional)
# =========================================================================
if ($IncludeStop -and -not $Review) {
    $l = Do-Step "7  STOP button" @(
        "Press STOP on the mount panel once. Then turn tracking back on (hand control: Menu > Tracking > Mode > Alt-Az).")
    if ($l) {
        $p = Last $l 'STOP pressed'
        $off = Last $l 'not re-asserted'
        $on = Last $l $trackOn
        if (-not $p) { Add-Result "STOP" "NO EVIDENCE" "no 'STOP pressed' line" @() }
        elseif ($off -and -not $on) { Add-Result "STOP" "KNOWN ISSUE" "STOP stopped the mount and left tracking OFF (being fixed); turn tracking back on" @($p, $off) }
        else { Add-Result "STOP" "PASS" "STOP stopped the mount; tracking is on afterwards" @($p, $off, $on) }
    }
}

# =========================================================================
# Camera stream health (whole run)
# =========================================================================
$all = Read-LogFrom 0
$ct = @(Grep $all 'CaptureThread\] Stopped\D+\d+ frames captured')
if ($ct.Count -gt 0) {
    $tf = 0; $tt = 0; $td = 0; $to = 0
    foreach ($c in $ct) { if ($c -match '(\d+) frames captured, (\d+) timeouts, (\d+) SDK drops, (\d+) overruns') { $tf += [long]$Matches[1]; $tt += [long]$Matches[2]; $td += [long]$Matches[3]; $to += [long]$Matches[4] } }
    $badN = $tt + $td + $to
    $v = if ($badN -eq 0) { "PASS" } elseif ($tf -gt 0 -and ($badN / $tf) -lt 0.001) { "WARN" } else { "FAIL" }
    Write-Host ""
    Add-Result "Camera stream" $v "$tf frames this run, $tt timeouts, $td SDK drops, $to overruns" ($ct | Select-Object -Last 3)
}

# =========================================================================
# Still being developed: evidence only, not scored
# =========================================================================
Write-Host ""
Write-Host "== In development (evidence collected, not scored)" -ForegroundColor White
$af = Grep $all '\[AF\] Autofocus starting|\[FOCUS\] autofocus (succeeded|failed)|\[AF\] .*(failed|aborted|Fine fit)'
Add-Result "Autofocus" "IN DEVELOPMENT" "$(@(Grep $all '\[AF\] Autofocus starting').Count) run(s) this session; the focus score it climbs is not calibrated for the real camera yet" $af
$ae = Grep $all '\[AE\] Auto mode|AE settled|AE did not|AE: CLIPPING'
Add-Result "Auto-exposure" "IN DEVELOPMENT" "$(@(Grep $all 'AE settled').Count) settle(s), $(@(Grep $all 'AE: CLIPPING').Count) clipping correction(s)" $ae
$sh = Grep $all '\[SHARP\] CEILING'
Add-Result "Focus / sharpness score" "IN DEVELOPMENT" "$(if ($sh) { 'the app says its scale is wrong (pinned at the top or bottom)' } else { 'no ceiling warning this run' })" $sh
$se = Grep $all '\[SEEING\] planet: seeing'
Add-Result "Seeing readout" "IN DEVELOPMENT" "$($se.Count) reading(s); known to read 0.00`" with impossible r0 on a planet" ($se | Select-Object -Last 2)
$lk = @(Grep $all 'Auto-acquire complete - LOCKED').Count; $ab = @(Grep $all 'Guiding abandoned').Count
Add-Result "PLANET LOCK guiding" "IN DEVELOPMENT" "$lk lock(s), $ab abandon(s) this run; it gives up when the altitude wobbles" (Grep $all 'Guiding abandoned|Auto-acquire complete' | Select-Object -Last 3)
$pm = Last $all '\[POINT\] model: '
Add-Result "Pointing model" "IN DEVELOPMENT" "$(if ($pm -match 'held back') { 'the spread guard is in this build' } else { 'the spread guard (PR 300) is not in this build, or no model was fitted' })" @($pm)
$rc = Grep $all '\[READY\] Re-check requested'
Add-Result "Re-check button" "IN DEVELOPMENT" "$(if ($rc) { "$($rc.Count) press(es) reached the app" } else { 'no press has ever reached the app (fix 3)' })" $rc
Add-Result "Sky self-test" "IN DEVELOPMENT" "not judged here" (Grep $all '\[SKYRUN\] (self-test|refused)' | Select-Object -Last 2)

# =========================================================================
# Report
# =========================================================================
$desk = [Environment]::GetFolderPath("Desktop")
$out = Join-Path $desk "sky_proof_$stamp.txt"
$sb = New-Object System.Text.StringBuilder
[void]$sb.AppendLine("RadukCapture sky proof $stamp")
[void]$sb.AppendLine("log: $Log")
[void]$sb.AppendLine("target: $Target   mode: $(if ($Review) { 'review' } else { 'guided' })")
[void]$sb.AppendLine("first log line: $($all | Select-Object -First 1)")
[void]$sb.AppendLine("")
foreach ($r in $results) {
    [void]$sb.AppendLine(("{0,-15} {1}: {2}" -f $r.Verdict, $r.Name, $r.Detail))
    foreach ($e in $r.Evidence) { [void]$sb.AppendLine("                | $e") }
}
$counts = $results | Group-Object Verdict | ForEach-Object { "$($_.Count) $($_.Name)" }
[void]$sb.AppendLine("")
[void]$sb.AppendLine("summary: $($counts -join ', ')")
[System.IO.File]::WriteAllText($out, $sb.ToString(), (New-Object System.Text.UTF8Encoding $false))
Write-Host ""
Write-Host "Summary: $($counts -join ', ')" -ForegroundColor White
Write-Host "Report saved: $out"
Write-Host "Send it with REPORT or drop it in the chat. Nothing was changed on the rig."
