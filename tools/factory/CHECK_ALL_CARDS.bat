@echo off
rem Card check: plug in the ROBOT over USB (close the serial monitor). It asks for every code
rem card one by one (plus the calibration card and the empty slot), records the slot sensors
rem for 3 seconds each and saves one report: logs\card_check_<date>_<time>.txt
rem Only reads; nothing on the robot is changed.
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0scripts\card_check.ps1"
echo.
echo Done. You can close this window.
pause
