@echo off
rem Driver 1 Pro setup (C670). Opens the graphical setup; this black window closes by itself.
start "" "%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe" -NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File "%~dp0setup\install.ps1"
