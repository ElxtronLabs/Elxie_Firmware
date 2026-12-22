# Card check: reads every code card one by one (and the calibration card and the empty slot),
# records the 6 slot sensors for each, and writes one report file to send to the developers.
# Only reads: uses the robot's "cardtest" stream; nothing on the robot is changed.
# Used by CHECK_ALL_CARDS.bat. Report: logs\card_check_<date>_<time>.txt
$ErrorActionPreference = "Continue"
$root = (Resolve-Path (Join-Path (Split-Path -Parent $MyInvocation.MyCommand.Path) "..\..\..")).Path
New-Item -ItemType Directory -Force -Path "$root\logs" | Out-Null
$stamp = Get-Date -Format "yyyyMMdd_HHmm"
$report = "$root\logs\card_check_$stamp.txt"
$out = New-Object System.Collections.Generic.List[string]
function Say($text, $color) { if ($color) { Write-Host $text -ForegroundColor $color } else { Write-Host $text }; $out.Add($text) }
function Finish($code) {
    $out | Set-Content -Path $report -Encoding UTF8
    Write-Host ""
    Write-Host "Report saved: $report" -ForegroundColor Green
    Write-Host "Send this file to the developers." -ForegroundColor Green
    try { Start-Process notepad.exe $report } catch {}
    exit $code
}

# ---- serial port (same detection as robot_checks.ps1)
$named = @(Get-CimInstance Win32_PnPEntity | Where-Object { $_.Name -match "\((COM\d+)\)" } | ForEach-Object {
    $null = $_.Name -match "\((COM\d+)\)"; [pscustomobject]@{ Port = $Matches[1]; Name = $_.Name } })
$usb = @($named | Where-Object { $_.Name -match "CH34|CP210|USB.?SERIAL|USB.?UART|USB.?Enhanced|JTAG" })
$ports = if ($usb.Count) { $usb.Port } else { [System.IO.Ports.SerialPort]::GetPortNames() }
if (@($ports).Count -eq 0) { Say "No COM port found. Plug the ROBOT in over USB." Red; Finish 1 }
$port = @($ports | Sort-Object { [int]($_ -replace "\D", "") })[-1]
$sp = New-Object System.IO.Ports.SerialPort $port, 115200
$sp.DtrEnable = $false; $sp.RtsEnable = $false; $sp.ReadTimeout = 200; $sp.NewLine = "`n"
$sp.ReadBufferSize = 65536  # cardtest keeps streaming while you change cards
try { $sp.Open() } catch { Say "Could not open $port (close serial monitors / dashboards): $_" Red; Finish 1 }
Start-Sleep -Milliseconds 300
$null = $sp.ReadExisting()

function ReadLinesFor($seconds) {
    $lines = New-Object System.Collections.Generic.List[string]
    $end = (Get-Date).AddSeconds($seconds)
    while ((Get-Date) -lt $end) {
        try { $l = $sp.ReadLine().TrimEnd("`r") } catch [System.TimeoutException] { continue }
        $lines.Add($l)
    }
    return $lines
}
function Ask($cmd, $pattern, $seconds) {
    $null = $sp.ReadExisting()
    $sp.WriteLine($cmd)
    foreach ($l in (ReadLinesFor $seconds)) { if ($l -match $pattern) { return $l } }
    return $null
}

Say "ELXIE card check  $(Get-Date -Format 'yyyy-MM-dd HH:mm')  port $port"
$remote = Ask "remote?" "^REMOTE " 2
if (-not $remote) { Say "The robot did not answer. Is the Home firmware on it, and the serial monitor closed?" Red; $sp.Close(); Finish 1 }
Say $remote
$cardsLine = Ask "cards?" "^CARDS " 2
Say ("Robot card settings: " + $cardsLine)
$irinfo = Ask "irinfo?" "^IRINFO " 2
Say ("Channel map: " + $irinfo)
# thresholds per channel from "CARDS thresholds ch14 718, ch8 452, ..."
$thr = @{}
if ($cardsLine) { foreach ($m in [regex]::Matches($cardsLine, "ch(\d+) (\d+)")) { $thr[[int]$m.Groups[1].Value] = [int]$m.Groups[2].Value } }

# ---- cards: code, name. Expected cells b0..P: white = 1, b0..b4 = code bits, P = odd parity
$cards = @(
    @(1, "START"), @(2, "STOP"), @(3, "Forward"), @(4, "Back"), @(5, "Turn left"), @(6, "Turn right"),
    @(7, "Spin"), @(8, "Wait"), @(9, "Beep"), @(10, "Flash lights"), @(11, "Happy"),
    @(12, "Profile A - Owl"), @(13, "Profile B - Turtle"), @(14, "Oops"), @(15, "Clear"),
    @(-1, "EMPTY slot (no card)"), @(-2, "CALIBRATE card, WHITE end first"), @(-3, "CALIBRATE card, BLACK end first"))
function Expected($code) {
    if ($code -eq -1 -or $code -eq -3) { return "BBBBBB" }
    if ($code -eq -2) { return "WWWWWW" }
    $ones = 0; $s = ""
    for ($i = 0; $i -lt 5; $i++) { if ($code -band (1 -shl $i)) { $s += "W"; $ones++ } else { $s += "B" } }
    if ($ones % 2 -eq 0) { $s += "W" } else { $s += "B" }
    return $s
}
$cellNames = @("b0", "b1", "b2", "b3", "b4", "P")

Write-Host ""
Write-Host "For each card: push it FULLY down, keep it still, press Enter. It records 3 seconds." -ForegroundColor Yellow
Write-Host "Type S then Enter to skip a card you don't have. Take each card out before the next." -ForegroundColor Yellow
$null = Ask "cardtest" "^CARDTEST ON" 2   # live readings, 4 per second

$summary = New-Object System.Collections.Generic.List[string]
$raw = New-Object System.Collections.Generic.List[string]
foreach ($c in $cards) {
    $code = $c[0]; $name = $c[1]; $exp = Expected $code
    Write-Host ""
    $ans = Read-Host ("Card: {0}{1}  (expected b0..P {2})  Enter = record, S = skip" -f $name, $(if ($code -gt 0) { " (code $code)" } else { "" }), $exp)
    if ($ans -match "^\s*[sS]") { $summary.Add(("{0,-34} skipped" -f $name)); continue }
    $null = $sp.ReadExisting()
    $lines = @(ReadLinesFor 3 | Where-Object { $_ -match "^CARD " })
    $raw.Add("=== $name  expected b0..P $exp")
    foreach ($l in $lines) { $raw.Add($l) }
    if ($lines.Count -eq 0) { Say "  no readings (is cardtest running? robot busy?)" Red; $summary.Add(("{0,-34} NO DATA" -f $name)); continue }
    # per cell: values, W count, channel
    $vals = @{}; $wc = @{}; $chOf = @{}
    foreach ($n in $cellNames) { $vals[$n] = New-Object System.Collections.Generic.List[int]; $wc[$n] = 0 }
    $okCount = 0; $decoded = @{}
    foreach ($l in $lines) {
        foreach ($m in [regex]::Matches($l, "(P|b[0-4])\(ch(\d+)\)=(\d+)([WB])")) {
            $n = $m.Groups[1].Value; $chOf[$n] = [int]$m.Groups[2].Value
            $vals[$n].Add([int]$m.Groups[3].Value); if ($m.Groups[4].Value -eq "W") { $wc[$n]++ }
        }
        $d = ($l -split "\|")[-1].Trim()
        if ($decoded.ContainsKey($d)) { $decoded[$d]++ } else { $decoded[$d] = 1 }
        if ($code -gt 0 -and $d -match "^code $code\b") { $okCount++ }
        if ($code -eq -1 -and $d -eq "empty") { $okCount++ }
    }
    $pct = [math]::Round(100 * $okCount / $lines.Count)
    $problems = @()
    $cellText = @()
    for ($i = 0; $i -lt 6; $i++) {
        $n = $cellNames[$i]; $v = $vals[$n]
        if ($v.Count -eq 0) { continue }
        $min = ($v | Measure-Object -Minimum).Minimum; $max = ($v | Measure-Object -Maximum).Maximum
        $avg = [math]::Round(($v | Measure-Object -Average).Average)
        $want = $exp[$i]
        $w = $wc[$n]; $b = $v.Count - $w
        $state = if ($w -eq $v.Count) { "W" } elseif ($b -eq $v.Count) { "B" } else { "W/B" }
        $t = if ($thr.ContainsKey($chOf[$n])) { $thr[$chOf[$n]] } else { 0 }
        $cellText += ("{0}(ch{1}) avg {2} [{3}-{4}] line {5} -> {6} want {7}" -f $n, $chOf[$n], $avg, $min, $max, $t, $state, $want)
        if ($state -ne [string]$want) { $problems += ("{0}(ch{1}) reads {2}, should be {3}" -f $n, $chOf[$n], $state, $want) }
    }
    $verdict = if ($code -lt -1) { "info" } elseif ($pct -ge 90) { "OK" } elseif ($pct -gt 0) { "UNSTABLE" } else { "FAIL" }
    $decText = ($decoded.GetEnumerator() | Sort-Object Value -Descending | ForEach-Object { "$($_.Key) x$($_.Value)" }) -join ", "
    $color = if ($verdict -eq "OK" -or $verdict -eq "info") { "Green" } elseif ($verdict -eq "UNSTABLE") { "Yellow" } else { "Red" }
    Say ("  {0}: {1}% read right ({2} readings). Robot decoded: {3}" -f $verdict, $pct, $lines.Count, $decText) $color
    foreach ($p in $problems) { Say "    $p" $color }
    $summary.Add(("{0,-34} {1,-8} {2,3}% | {3}" -f $name, $verdict, $pct, ($problems -join "; ")))
    foreach ($ct in $cellText) { $summary.Add("      $ct") }
}
$null = Ask "cardtest" "^CARDTEST OFF" 2
$sp.Close()

Write-Host ""
Write-Host "Optional ruler measurements (Enter to skip):" -ForegroundColor Yellow
$m1 = Read-Host "  Distance between the centres of the FIRST and LAST slot sensor, in mm"
$m2 = Read-Host "  With a card fully in: which side of the card touches the slot wall, and how far (mm) the nearest sensor centre is from that wall"
$m3 = Read-Host "  Printer and paper (e.g. laser, 250 gsm matte)"

Say ""
Say "================ SUMMARY ================"
foreach ($s in $summary) { Say $s }
Say ""
Say "Ruler: sensor span first-last = $m1 mm | card position: $m2 | print: $m3"
Say ""
Say "================ RAW cardtest READINGS ================"
foreach ($r in $raw) { $out.Add($r) }
Finish 0
