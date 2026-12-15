@echo off
chcp 65001 >nul
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0installer_core.ps1" -Action uninstall
echo.
pause
