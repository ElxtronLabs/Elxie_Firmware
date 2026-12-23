@echo off
rem DEVELOPMENT ONLY: builds and flashes the HOME firmware with every mission open (esp32s3_unlocked),
rem to test a later adventure without winning the earlier ones. No stars are written.
rem Flash FLASH_HOME_FIRMWARE.bat again afterwards for the normal locks. Log: logs\home_flash.log
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0scripts\home_firmware.ps1" -Action flash -EnvName esp32s3_unlocked
echo.
echo Done. You can close this window.
pause
