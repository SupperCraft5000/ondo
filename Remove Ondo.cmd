@echo off
title Remove Ondo
where pwsh >nul 2>nul || (echo Please install PowerShell 7 first: winget install Microsoft.PowerShell & pause & exit /b 1)
pwsh -NoProfile -ExecutionPolicy Bypass -File "%~dp0install.ps1" -Remove %*
echo.
pause
