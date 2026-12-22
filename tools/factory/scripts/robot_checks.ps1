# Factory checks for the robot (Home firmware, on USB):
#   -Action calmag   : compass calibration (the robot spins in place for 6 s and saves)
#   -Action tilttest : guided tilt test, prints the IMU settings for blocks_config.h
#   -Action calcards : card slot calibration (empty slot, white card, black card), then a card check
# Used by CALIBRATE_COMPASS.bat, TILT_TEST.bat and CALIBRATE_CARDS.bat. Log: logs\robot_checks.log
param([ValidateSet("calmag", "tilttest", "calcards")][string]$Action = "calmag")
$ErrorActionPreference = "Continue"
$root = (Resolve-Path (Join-Path (Split-Path -Parent $MyInvocation.MyCommand.Path) "..\..\..")).Path  # tools\factory\scripts\ -> repo root
New-Item -ItemType Directory -Force -Path "$root\logs" | Out-Null
Start-Transcript -Path "$root\logs\robot_checks.log" -Append | Out-Null
function Done($code) { Stop-Transcript | Out-Null; exit $code }

$named = @(Get-CimInstance Win32_PnPEntity | Where-Object { $_.Name -match "\((COM\d+)\)" } | ForEach-Object {
    $null = $_.Name -match "\((COM\d+)\)"; [pscustomobject]@{ Port = $Matches[1]; Name = $_.Name } })
$usb = @($named | Where-Object { $_.Name -match "CH34|CP210|USB.?SERIAL|USB.?UART|USB.?Enhanced|JTAG" })
$ports = if ($usb.Count) { $usb.Port } else { [System.IO.Ports.SerialPort]::GetPortNames() }
if (@($ports).Count -eq 0) { Write-Host "No COM port found. Plug the ROBOT in over USB." -ForegroundColor Red; Done 1 }
$port = @($ports | Sort-Object { [int]($_ -replace "\D", "") })[-1]
if (@($ports).Count -gt 1) { Write-Host "Several ports ($($ports -join ', ')), using $port. Plug in only the robot." -ForegroundColor Yellow }

$sp = New-Object System.IO.Ports.SerialPort $port, 115200
$sp.DtrEnable = $false; $sp.RtsEnable = $false; $sp.ReadTimeout = 300; $sp.NewLine = "`n"
try { $sp.Open() } catch { Write-Host "Could not open $port (close serial monitors / dashboards): $_" -ForegroundColor Red; Done 1 }
Start-Sleep -Milliseconds 300
$null = $sp.ReadExisting()

function ReadUntil($pattern, $seconds) {
    $end = (Get-Date).AddSeconds($seconds)
    while ((Get-Date) -lt $end) {
        try { $line = $sp.ReadLine().TrimEnd("`r") } catch [System.TimeoutException] { continue }
        if ($line -match "^(MAGCAL|COMPASS|TILT|REMOTE|BUSY|CALCARDS|CARDS )") {
            $color = if ($line -match "FAILED|UNCLEAR|CHANGE|BUSY") { "Red" } elseif ($line -match "STEP") { "Yellow" } else { "Cyan" }
            Write-Host $line -ForegroundColor $color
        }
        if ($line -match $pattern) { return $line }
    }
    return $null
}

$sp.WriteLine("remote?")
if (-not (ReadUntil "^REMOTE " 3)) { Write-Host "The robot did not answer. Is the Home firmware (FLASH_HOME_FIRMWARE.bat) on it?" -ForegroundColor Red; $sp.Close(); Done 1 }

if ($Action -eq "calmag") {
    Write-Host ""
    Write-Host "Put the robot on a flat floor, at least 1 m from metal, magnets, speakers and laptops." -ForegroundColor Yellow
    Write-Host "Keep the USB cable loose: the robot spins in place for 6 seconds." -ForegroundColor Yellow
    Read-Host "Press Enter to start"
    $sp.WriteLine("calmag")
    $res = ReadUntil "^MAGCAL (OK|FAILED|CANCELLED)" 15
    $sp.WriteLine("compass?"); $null = ReadUntil "^COMPASS " 3
    $sp.Close()
    if ($res -match "^MAGCAL OK") { Write-Host "COMPASS_RESULT=OK (saved on the robot)" -ForegroundColor Green; Done 0 }
    Write-Host "COMPASS_RESULT=FAILED  (run it again on a flat floor away from metal)" -ForegroundColor Red
    Done 1
}

if ($Action -eq "calcards") {
    Write-Host ""
    Write-Host "Card slot calibration. You need the CALIBRATE card (white strip on one end, black on the other)" -ForegroundColor Yellow
    Write-Host "and the FORWARD card. Push each card fully down and keep it still while it measures (1 second)." -ForegroundColor Yellow
    $steps = @(
        @{ Cmd = "empty"; Ask = "1/4  Take every card out: the slot must be EMPTY." },
        @{ Cmd = "white"; Ask = "2/4  Put the CALIBRATE card in WHITE end first, fully down." },
        @{ Cmd = "black"; Ask = "3/4  Turn the CALIBRATE card round: BLACK end first, fully down." })
    foreach ($st in $steps) {
        Write-Host ""
        Read-Host "$($st.Ask)  Then press Enter"
        $null = $sp.ReadExisting()
        $sp.WriteLine("calcard $($st.Cmd)")
        if (-not (ReadUntil "^CALCARDS $($st.Cmd.ToUpper()) " 5)) { Write-Host "No answer from the robot. Is the latest Home firmware on it?" -ForegroundColor Red; $sp.Close(); Done 1 }
    }
    $sp.WriteLine("calcard save")
    $res = ReadUntil "^CALCARDS (OK|FAILED)" 5
    if (-not ($res -match "^CALCARDS OK")) {
        $sp.Close()
        Write-Host "CARDS_RESULT=FAILED  (see the line above; push the cards fully in and run again)" -ForegroundColor Red
        Done 1
    }

    # 4/4: which way round this robot's slot reads the strip (some slots are built mirror-image)
    Write-Host ""
    Read-Host "4/4  Take the calibration card out and put the FORWARD card in, fully down, and hold it still.  Then press Enter"
    Start-Sleep -Milliseconds 400
    $null = $sp.ReadExisting()
    $sp.WriteLine("calcard orient")
    $res = ReadUntil "^CALCARDS (ORIENT|FAILED)" 5
    if (-not ($res -match "^CALCARDS ORIENT OK")) {
        $sp.Close()
        if ($res -match "use calcard") { Write-Host "This robot's firmware has no 'calcard orient': flash the latest Home firmware first." -ForegroundColor Red }
        Write-Host "CARDS_RESULT=FAILED  (direction not found: use the Forward card, pushed fully in, and run again)" -ForegroundColor Red
        Done 1
    }
    Read-Host "Take the Forward card out.  Then press Enter"

    Write-Host ""
    Write-Host "Check: put action cards in one at a time (take each out before the next). 20 seconds..." -ForegroundColor Yellow
    $end = (Get-Date).AddSeconds(20)
    $good = 0; $bad = 0
    while ((Get-Date) -lt $end) {
        try { $line = $sp.ReadLine().TrimEnd("`r") } catch [System.TimeoutException] { continue }
        if ($line -match "^\[Cards\] slot reads b0\.\.P (\S+) -> code (\d+) (.+)$") {
            $good++; Write-Host ("  read: {0,-11} (cells {1}, code {2})" -f $Matches[3].Trim(), $Matches[1], $Matches[2]) -ForegroundColor Green
        } elseif ($line -match "^\[Cards\] slot reads b0\.\.P (\S+) -> BAD PARITY") {
            $bad++; Write-Host ("  not read (cells {0}): push the card fully in, or check it was printed at 100% size" -f $Matches[1]) -ForegroundColor Red
        }
    }
    $sp.Close()
    Write-Host ""
    Write-Host "Cards read: $good, bad reads: $bad"
    Write-Host "CARDS_RESULT=OK (calibration saved on the robot)" -ForegroundColor Green
    Done 0
}

# tilttest
Write-Host ""
Write-Host "Hold the robot in your hand. Follow the prompts (also shown on the robot's screen):" -ForegroundColor Yellow
Write-Host "  1. level   2. NOSE (front) down about 45 degrees   3. RIGHT side down about 45 degrees" -ForegroundColor Yellow
Write-Host "Each pose is held for 6 seconds." -ForegroundColor Yellow
Read-Host "Press Enter to start"
$sp.WriteLine("tilttest")
$res = ReadUntil "^TILT RESULT" 30
$sp.Close()
if ($res -match "MATCHES") { Write-Host "TILT_RESULT=OK (blocks_config.h is correct)" -ForegroundColor Green; Done 0 }
if ($res -match "CHANGE") { Write-Host "TILT_RESULT=CHANGE  -> send this TILT RESULT line to Claude / put the values in src\blocks\blocks_config.h" -ForegroundColor Yellow; Done 0 }
Write-Host "TILT_RESULT=FAILED  (tip further and hold still, then run again)" -ForegroundColor Red
Done 1
