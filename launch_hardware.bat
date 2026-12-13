@echo off
REM launch_hardware.bat - bring the HARDWARE build up to date, then launch it.
REM
REM The twin of launch_emulator.bat, which has rebuilt the emulator before
REM every launch since 2026-11-09. Nothing did that for the hardware exe:
REM only build_all.bat or try_branch.bat rebuilt build\Release. On
REM 2026-12-11 the scope ran from 17:44 to 22:36 on a hardware exe built
REM on Dec 8, four merges behind master, while the emulator was current,
REM and the owner saw "newer panels in the emulator" (2026-12-12). Both
REM builds compile the same panels (docs\Build-Parity.md); the exe was old.
REM
REM Use this to start the app at the scope. The build is incremental: with
REM nothing changed it takes seconds. If it fails, the old exe is NOT
REM launched. The app also checks itself at startup and says OUT OF DATE in
REM the title bar if it was started some other way after a pull.

setlocal
set CMAKE="D:\Program Files\CMake\bin\cmake.exe"
if not exist %CMAKE% set CMAKE=cmake

set EXE=%~dp0build\Release\RadukCapture.exe

REM A running copy holds the exe and the link fails (LNK1104). Say so
REM instead of killing it: it may be mid-recording.
tasklist /FI "IMAGENAME eq RadukCapture.exe" 2>nul | find /I "RadukCapture.exe" >nul
if not errorlevel 1 (
    echo.
    echo  *** RadukCapture is already running. Close it first, then run this again. ***
    goto :end
)

pushd "%~dp0"
echo.
echo  Bringing the hardware build up to date...
%CMAKE% -S . -B build >nul
if errorlevel 1 goto :failed
%CMAKE% --build build --config Release
if errorlevel 1 goto :failed
popd

echo.
echo  Launching RadukCapture (camera, focuser and mount)...
echo.
start "" "%EXE%"
goto :end

:failed
popd
echo.
echo  *** Build failed - not launching an out-of-date exe. ***

:end
endlocal
