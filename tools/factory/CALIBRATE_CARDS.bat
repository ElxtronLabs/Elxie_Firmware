@echo off
rem Card slot calibration (factory step, once per robot): plug in the ROBOT (Home firmware)
rem over USB. You need the ALL-WHITE and ALL-BLACK calibration cards (Elxie_Code_Cards.pdf,
rem printed at 100%% size). Follow the prompts; then try a few action cards.
rem Log: logs\robot_checks.log
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0scripts\robot_checks.ps1" -Action calcards
echo.
echo Done. You can close this window.
pause
