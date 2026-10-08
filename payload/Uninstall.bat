@echo off
rem Double-click to remove the patch and restore the original files.
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0uninstall.ps1" %*
echo.
pause
