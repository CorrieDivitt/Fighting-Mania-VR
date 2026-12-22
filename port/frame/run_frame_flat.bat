@echo off
rem Fighting Mania VR F4: send the flat (no VR) Linux arm64 build to the Steam Frame, run it for a few minutes, bring the logs back.
rem   port\frame\run_frame_flat.bat address [seconds]     address of the headset; seconds = how long the game runs (default 240)
rem   port\frame\run_frame_flat.bat --dry-run [seconds]   only checks the files and the tools; contacts nothing
rem Needs: tar and ssh (Windows 10). Type the headset's password when ssh asks (once), then look at / listen to the headset.
rem The two big game data files (main_flash.bin, card1.bin; 49 MB) are NOT sent here: push_frame_flat_data.bat does that once.
rem Writes on the headset only inside ~/fightingmania: program\ is replaced, data\ gets the small files, user\ (saves, logs) is never touched.
setlocal EnableDelayedExpansion
rem started from PowerShell 7, Windows PowerShell inherits its module path and loses Get-FileHash; empty = the default path
set "PSModulePath="
set "HERE=%~dp0"
set "REPO=F:\FightingMania\repo"
set "WORKDIR=F:\FightingMania\work\frame"
set "PROG=%WORKDIR%\out\FightingManiaVR_flat"
set "LOGDIR=%WORKDIR%\logs"
set "LOG=%LOGDIR%\frame_flat.txt"
set "DRY="
set "ADDR="
set "SECS=240"
if /i "%~1"=="--dry-run" (set "DRY=1") else (set "ADDR=%~1")
if not "%~2"=="" set "SECS=%~2"
set /a CHK=%SECS% 2>nul
if "%CHK%"=="0" (echo seconds must be a number above 0. & exit /b 1)
if "%CHK%"=="" (echo seconds must be a number. & exit /b 1)

where ssh >nul 2>&1 || (echo ssh was not found. & exit /b 1)
where tar >nul 2>&1 || (echo tar was not found. & exit /b 1)
set "MISSING="
for %%F in ("%PROG%" "%HERE%run_flat.sh" "%REPO%\game\game.toml" "%REPO%\game\GQ918_EAA_main.exe" "%REPO%\psxrecomp\bios\700b01.22g" "%REPO%\psxrecomp\bios\700B01.toml" "%REPO%\data573\main_flash.bin" "%REPO%\data573\card1.bin" "%REPO%\data573\cart_eeprom.bin" "%REPO%\data573\cart_id.bin" "%REPO%\data573\h8_response.bin" "%REPO%\data573\m48t58.bin") do (
  if not exist "%%~F" (echo MISSING: %%~F & set "MISSING=1")
)
if defined MISSING (echo Build the program first with build_flat.sh in WSL; the game files come from your own setup. & exit /b 1)
if defined DRY (
  echo Dry run: ssh, tar, the program, run_flat.sh and all game files found. Run time would be %SECS% s. Nothing was sent.
  for %%F in ("%PROG%") do echo Program: %%~fF, %%~zF bytes
  powershell -NoProfile -Command "(Get-FileHash -Algorithm MD5 -LiteralPath '%PROG%').Hash.ToLower() + '  program md5'"
  exit /b 0
)
if "%ADDR%"=="" (echo Usage: run_frame_flat.bat address [seconds] & exit /b 1)
if not exist "%LOGDIR%" mkdir "%LOGDIR%"
if exist "%LOG%" move /y "%LOG%" "%LOGDIR%\frame_flat_before.txt" >nul
set "STAGE=%TEMP%\fm_frame_flat_send"
if exist "%STAGE%" rmdir /s /q "%STAGE%"
mkdir "%STAGE%\program" "%STAGE%\data\game" "%STAGE%\data\psxrecomp\bios" || exit /b 1
copy /y "%PROG%" "%STAGE%\program\FightingManiaVR_flat" >nul || exit /b 1
copy /y "%HERE%run_flat.sh" "%STAGE%\program\run_flat.sh" >nul || exit /b 1
copy /y "%REPO%\game\game.toml" "%STAGE%\data\game\game.toml" >nul || exit /b 1
copy /y "%REPO%\game\GQ918_EAA_main.exe" "%STAGE%\data\game\GQ918_EAA_main.exe" >nul || exit /b 1
copy /y "%REPO%\psxrecomp\bios\700B01.toml" "%STAGE%\data\psxrecomp\bios\700B01.toml" >nul || exit /b 1
copy /y "%REPO%\psxrecomp\bios\700b01.22g" "%STAGE%\data\700b01.22g" >nul || exit /b 1
for %%N in (cart_eeprom cart_id h8_response m48t58) do copy /y "%REPO%\data573\%%N.bin" "%STAGE%\data\%%N.bin" >nul || exit /b 1
rem the checksum list the headset checks the data against (the two big files are hashed here, not copied)
powershell -NoProfile -ExecutionPolicy Bypass -File "%HERE%make_flat_manifest.ps1" -Repo "%REPO%" -Out "%STAGE%\data\data.md5" || exit /b 1

echo Copy to the Frame and run for %SECS% s (type the headset's password when asked)
"%SystemRoot%\System32\tar.exe" -cf - -C "%STAGE%" program data | ssh steamos@%ADDR% "mkdir -p ~/fightingmania && tar -xf - -C ~/fightingmania && bash ~/fightingmania/program/run_flat.sh %SECS%" > "%LOG%"
rmdir /s /q "%STAGE%"
echo.
echo Log: %LOG%
echo Key lines:
powershell -NoProfile -Command "Get-Content -LiteralPath '%LOG%' | Select-String -Pattern 'RESULT|STOPPED|GL GPU pipeline ready|OpenGL context created|falling back|Server Name|sample at|-- end|PROGRAM OUTPUT END|lib(pulse|pipewire|asound|X11|wayland)|libGL|libEGL' | ForEach-Object { $_.Line }"
endlocal
