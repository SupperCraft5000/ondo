@echo off
title Make Full Update
where pwsh >nul 2>nul || (echo Please install PowerShell 7 first: winget install Microsoft.PowerShell & pause & exit /b 1)
pwsh -NoProfile -ExecutionPolicy Bypass -File "%~dp0full-update.ps1" %*
echo.
pause
