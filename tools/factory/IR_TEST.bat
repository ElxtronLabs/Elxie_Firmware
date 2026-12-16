@echo off
rem IR sensor test page: plug in the ROBOT (Home firmware) by USB, close any serial monitor,
rem then press "Connect Elxie" in the page and pick the robot's COM port. Needs Edge or Chrome.
start "" msedge "%~dp0..\dashboards\ir-test\IrTest.html" 2>nul || start "" "%~dp0..\dashboards\ir-test\IrTest.html"
