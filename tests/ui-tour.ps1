# ============================================================
#  ui-tour.ps1 -- phase 178.0
#
#  Runs the ui-tour scenario (every window and panel tab, day and night)
#  on the emulator build and writes one contact sheet: every picture on a
#  single page, grouped by stage, each labelled with its window.
#
#    .\tests\ui-tour.ps1          # run, then write test_runs\ui_tour\index.html
#    .\tests\ui-tour.ps1 -Open    # and open it in the browser
#
#  Run it on StarMachine for the real screen scale; CI runs it too and
#  uploads the folder as the "ui-tour" artifact. Exit code: 0 with a
#  sheet, 1 when the scenario made no pictures.
# ============================================================
param([switch]$Open)

$root = Split-Path -Parent $PSScriptRoot
& (Join-Path $PSScriptRoot "run-scenarios.ps1") "ui-tour" | Out-Host

$box = Get-ChildItem (Join-Path $root "test_runs") -Directory -Filter "ui-tour_*" -ErrorAction SilentlyContinue |
       Sort-Object CreationTime | Select-Object -Last 1
$shots = if ($box) { Get-ChildItem (Join-Path $box.FullName "shots") -Filter *.png -ErrorAction SilentlyContinue } else { @() }
if (-not $shots) { Write-Host "The tour made no pictures (see the sandbox's report.txt)."; exit 1 }

$out = Join-Path $root "test_runs\ui_tour"
if (Test-Path $out) { Remove-Item $out -Recurse -Force }
New-Item -ItemType Directory -Force -Path $out | Out-Null
Copy-Item $shots.FullName $out
Copy-Item (Join-Path $box.FullName "report.txt") $out -ErrorAction SilentlyContinue

# Stage = the shot name before the first '_'; window = the rest.
$enc = { param($s) [System.Net.WebUtility]::HtmlEncode($s) }
$html = @("<!doctype html><meta charset=utf-8><title>RadukCapture UI tour</title>",
          "<style>body{background:#111;color:#ddd;font:13px Segoe UI,sans-serif;margin:16px}",
          "h2{margin:24px 0 8px;font-size:15px;color:#9cf}.g{display:flex;flex-wrap:wrap;gap:12px}",
          "figure{margin:0;background:#1b1b1b;padding:6px;border:1px solid #333}",
          "img{display:block;max-width:560px;max-height:420px}figcaption{margin-top:4px;color:#aaa}</style>",
          "<h1>UI tour: $($box.Name)</h1>")
$groups = $shots | Group-Object { ($_.BaseName -split '_', 2)[0] }
foreach ($g in $groups) {
    $html += "<h2>$(& $enc $g.Name)</h2><div class=g>"
    foreach ($f in ($g.Group | Sort-Object Name)) {
        $win = ($f.BaseName -split '_', 2)[1]
        $html += "<figure><a href=`"$($f.Name)`"><img src=`"$($f.Name)`"></a><figcaption>$(& $enc $win)</figcaption></figure>"
    }
    $html += "</div>"
}
# Phase 178.1: the fit check's findings, from the sandbox's log.
$log = Get-ChildItem $box.FullName -Recurse -Filter raduk_log.txt -ErrorAction SilentlyContinue | Select-Object -First 1
$fit = if ($log) { Select-String -Path $log.FullName -SimpleMatch "[FIT]" | ForEach-Object { $_.Line } } else { @() }
Set-Content -Path (Join-Path $out "fit.txt") -Value $fit -Encoding UTF8
$clipped = @($fit | Where-Object { $_ -like "*[FIT] clipped:*" })
$html += "<h2>Text that does not fit: $($clipped.Count)</h2><pre style='white-space:pre-wrap'>" +
         (& $enc (($fit) -join "`n")) + "</pre>"
$sheet = Join-Path $out "index.html"
Set-Content -Path $sheet -Value ($html -join "`n") -Encoding UTF8
Write-Host "UI tour: $($shots.Count) pictures, $($groups.Count) stages, $($clipped.Count) clipped controls -> $sheet"
if ($Open) { Start-Process $sheet }
exit 0
