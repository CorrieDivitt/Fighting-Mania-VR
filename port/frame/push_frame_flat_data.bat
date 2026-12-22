@echo off
rem Fighting Mania VR F4: one-time (or after a data change) push of the two big game data files to the Steam Frame.
rem   port\frame\push_frame_flat_data.bat address       --dry-run   only checks the files
rem Only writes ~/fightingmania/data on the headset. The headset is asked twice for the password (check, then send), once if nothing needs sending.
setlocal
rem started from PowerShell 7, Windows PowerShell inherits its module path and loses Get-FileHash; empty = the default path
set "PSModulePath="
if /i "%~1"=="--dry-run" (
  powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0push_frame_flat_data.ps1" -DryRun
) else (
  powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0push_frame_flat_data.ps1" -Address "%~1"
)
