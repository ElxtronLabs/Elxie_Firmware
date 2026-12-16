# Elxie hand remote (ESP8266): flash the remote testbench or the normal remote firmware with PlatformIO.
# Used by REMOTE_TESTBENCH.bat and FLASH_REMOTE_FIRMWARE.bat. Logs: logs\remote_<action>.log
param([ValidateSet("testbench", "firmware")][string]$Action = "testbench")
$ErrorActionPreference = "Continue"
$root = (Resolve-Path (Join-Path (Split-Path -Parent $MyInvocation.MyCommand.Path) "..\..\..")).Path  # tools\factory\scripts\ -> repo root
$proj = Join-Path $root $(if ($Action -eq "testbench") { "firmware\testbench\remote" } else { "firmware\remote" })
New-Item -ItemType Directory -Force -Path "$root\logs" | Out-Null
Start-Transcript -Path "$root\logs\remote_$Action.log" -Force | Out-Null

function Done($code) { Stop-Transcript | Out-Null; exit $code }

# ---------------------------------------------------------------- PlatformIO
# Same place the PlatformIO installer and the VS Code extension use, so they share it.
$penv = Join-Path $env:USERPROFILE ".platformio\penv"
$pio = Join-Path $penv "Scripts\pio.exe"

function Find-Python {
    $cands = @()
    if (Get-Command py -ErrorAction SilentlyContinue) { $cands += ,@("py", "-3") }
    foreach ($n in "python", "python3") {
        $c = Get-Command $n -ErrorAction SilentlyContinue
        # skip the Microsoft Store placeholder (it only opens the Store)
        if ($c -and $c.Source -notmatch "WindowsApps") { $cands += ,@($c.Source) }
    }
    # Python that came with ESP-IDF (C:\Espressif), used for the Block Code firmware
    foreach ($pat in "C:\Espressif\tools\idf-python\*\python.exe", "C:\Espressif\python_env\*\Scripts\python.exe",
                     "$env:USERPROFILE\.espressif\tools\idf-python\*\python.exe") {
        Get-ChildItem $pat -ErrorAction SilentlyContinue | Sort-Object FullName -Descending | ForEach-Object { $cands += ,@($_.FullName) }
    }
    foreach ($c in $cands) {
        $exe = $c[0]; $pre = @($c | Select-Object -Skip 1)
        $v = & $exe @pre -c "import sys, venv; print('%d.%d' % sys.version_info[:2])" 2>$null
        if ($LASTEXITCODE -eq 0 -and $v -match "^3\.(\d+)$" -and [int]$Matches[1] -ge 8) { return ,$c }
    }
    return $null
}

if (-not (Test-Path $pio)) {
    Write-Host "=== Installing PlatformIO (first time only, a few minutes) ==="
    $py = Find-Python
    if (-not $py) {
        Write-Host ""
        Write-Host "Python 3 was not found. Install it from https://www.python.org/downloads/"
        Write-Host "(tick 'Add python.exe to PATH'), then run this again."
        Write-Host "REMOTE_RESULT=NO_PYTHON"
        Done 1
    }
    $exe = $py[0]; $pre = @($py | Select-Object -Skip 1)
    Write-Host "Using Python: $($py -join ' ')"
    & $exe @pre -m venv "$penv"
    & "$penv\Scripts\python.exe" -m pip install --upgrade pip 2>&1 | Out-Host
    & "$penv\Scripts\python.exe" -m pip install platformio 2>&1 | Out-Host
    if (-not (Test-Path $pio)) { Write-Host "REMOTE_RESULT=PIO_INSTALL_FAILED"; Done 1 }
}
& $pio --version

# ---------------------------------------------------------------- build
Write-Host "=== Building the remote $Action (first build downloads the ESP8266 tools, a few minutes) ==="
& $pio run -d "$proj" 2>&1 | ForEach-Object { "$_" } | Out-Host
if ($LASTEXITCODE -ne 0) { Write-Host "REMOTE_RESULT=BUILD_FAILED"; Done 1 }

# ---------------------------------------------------------------- port
Write-Host "=== Serial ports ==="
$named = @(Get-CimInstance Win32_PnPEntity | Where-Object { $_.Name -match "\((COM\d+)\)" } | ForEach-Object {
    $null = $_.Name -match "\((COM\d+)\)"; [pscustomobject]@{ Port = $Matches[1]; Name = $_.Name } })
$named | ForEach-Object { "$($_.Port)  $($_.Name)" }
$usb = @($named | Where-Object { $_.Name -match "CH34|CP210|USB.?SERIAL|USB.?UART" })
$ports = if ($usb.Count) { $usb.Port } else { [System.IO.Ports.SerialPort]::GetPortNames() }
if (@($ports).Count -eq 0) { Write-Host "No COM port found. Plug the remote's USB in."; Write-Host "REMOTE_RESULT=NO_PORT"; Done 1 }
$port = @($ports | Sort-Object { [int]($_ -replace "\D", "") })[-1]
if (@($ports).Count -gt 1) {
    Write-Host "Several USB serial ports: $($ports -join ', ') - using $port." -ForegroundColor Yellow
    Write-Host "If that is the robot, unplug the robot and run this again." -ForegroundColor Yellow
}

# ---------------------------------------------------------------- flash
Write-Host "=== Flashing the remote via $port (close the dashboard / serial monitors first) ==="
& $pio run -d "$proj" -t upload --upload-port $port 2>&1 | ForEach-Object { "$_" } | Out-Host
if ($LASTEXITCODE -ne 0) { Write-Host "REMOTE_RESULT=FLASH_FAILED (is $port busy?)"; Done 1 }
Write-Host "REMOTE_RESULT=FLASH_OK"

if ($Action -eq "testbench") {
    Write-Host ""
    Write-Host "Opening the remote dashboard. Press Connect remote, pick $port, then Restart remote." -ForegroundColor Yellow
    Start-Process msedge "`"$root\tools\dashboards\remote-testbench-ui\RemoteTestbench.html`""
} else {
    Write-Host "The remote runs its normal firmware again."
}
Done 0
