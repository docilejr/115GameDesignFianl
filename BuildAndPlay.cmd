@echo off
powershell.exe -NoProfile -STA -ExecutionPolicy Bypass -File "%~dp0BuildAndPlay.ps1"
if errorlevel 1 pause
