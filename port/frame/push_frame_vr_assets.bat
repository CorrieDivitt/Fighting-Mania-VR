@echo off
rem Fighting Mania VR F5: one-time (or after an asset change) push of the VR assets (models, art, hand list; about 21 MB) to the Steam Frame.
rem   port\frame\push_frame_vr_assets.bat address       --dry-run   only checks the files and prints the checksums
rem Only writes ~/fightingmania/assets on the headset. Asks the password twice (check, then send), once if nothing needs sending.
setlocal
rem started from PowerShell 7, Windows PowerShell inherits its module path and loses Get-FileHash; empty = the default path
set "PSModulePath="
if /i "%~1"=="--dry-run" (
  powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0push_frame_vr_assets.ps1" -DryRun
) else (
  powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0push_frame_vr_assets.ps1" -Address "%~1"
)
