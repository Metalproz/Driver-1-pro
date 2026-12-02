@echo off
rem Driver 1 Pro setup (C670). Opens the graphical setup; this black window closes by itself.
rem C762 (#293): opened inside the zip, Windows copies only this file: say so instead of closing silently
if not exist "%~dp0setup\install.ps1" goto nozip
start "" "%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe" -NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File "%~dp0setup\install.ps1"
exit /b 0
:nozip
echo.
echo   Driver 1 Pro: please unzip the download first.
echo.
echo   Right-click the downloaded zip file, choose "Extract All...", then open the new
echo   folder and double-click "Install Driver 1 Pro.bat" there.
echo.
pause
exit /b 1
