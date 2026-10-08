@echo off
rem Double-click to install the patch (finds your GOG copy of Gangsters automatically).
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0install.ps1" %*
echo.
pause
