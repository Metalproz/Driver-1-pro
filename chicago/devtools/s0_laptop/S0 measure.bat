@echo off
rem C201 laptop profile (Infrastructure #22; fully automatic since #47). Close every Driver game first, then just start
rem this. The game starts 8 times by itself (OpenGL 2x, Vulkan 2x, Vulkan (Beetle) 2x; each with Uncap CPU off and on;
rem + Vulkan 2x with smooth edges / with supersampling, C598),
rem goes to Take a Ride -> Miami -> Day on its own, measures 30 s and closes again. Nothing to click.
cd /d "%~dp0"
if exist "%~dp0fixpaths.ps1" powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0fixpaths.ps1"
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0s0_measure.ps1" %*
