@echo off
rem Card slot calibration (factory step, once per robot): plug in the ROBOT (Home firmware)
rem over USB. You need the CALIBRATE card (white strip on one end, black on the other) and the
rem FORWARD card (Elxie_Code_Cards.pdf, printed at 100%% size, laser). Four steps: empty slot,
rem white end, black end, then the Forward card (finds which way round this robot's slot reads).
rem Then try a few action cards. Log: logs\robot_checks.log
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0scripts\robot_checks.ps1" -Action calcards
echo.
echo Done. You can close this window.
pause
