@echo off
rem Runs tests\ui-tour.ps1 whatever the machine's PowerShell execution policy.
rem Windows blocks unsigned scripts by default ("running scripts is disabled
rem on this system"); -ExecutionPolicy Bypass lifts that for this one run only
rem and changes no setting. Arguments pass through: ui-tour.bat -Open
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0ui-tour.ps1" %*
