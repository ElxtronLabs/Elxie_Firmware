@echo off
rem Grid mat calibration (once per robot, and after changing the mat or wheels): plug in the
rem ROBOT (Home firmware) over USB, lay the printed grid mat flat. Three steps: line sensors
rem (by hand), a 3-square speed run, and 3 single steps to measure the stop trim.
rem Log: logs\robot_checks.log
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0scripts\robot_checks.ps1" -Action calgrid
echo.
echo Done. You can close this window.
pause
