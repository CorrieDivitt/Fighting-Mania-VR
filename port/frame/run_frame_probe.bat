@echo off
rem Fighting Mania VR F3: send the native probe to the Steam Frame, run it, bring the log back.
rem   port\frame\run_frame_probe.bat address         address of the headset (the way the Arcade Kit scripts take it)
rem   port\frame\run_frame_probe.bat --dry-run       only checks the files and the tools
rem Needs: tar and ssh (Windows 10). Type the headset's password when ssh asks (once), then put the headset on.
rem Writes on the headset only inside ~/fightingmania_frame_probe (it is created, nothing is deleted).
setlocal
set "HERE=%~dp0"
set "WORKDIR=F:\FightingMania\work\frame"
set "PROBE=%WORKDIR%\out\frame_probe"
set "LOGDIR=%WORKDIR%\logs"
set "LOG=%LOGDIR%\frame_probe.txt"
where ssh >nul 2>&1 || (echo ssh was not found. & exit /b 1)
if not exist "%PROBE%" (echo The probe is missing: %PROBE% - build it first with build_probe.sh in WSL. & exit /b 1)
if not exist "%HERE%run.sh" (echo run.sh is missing beside this script. & exit /b 1)
if /i "%~1"=="--dry-run" (echo Dry run: ssh, the probe and run.sh found. Nothing was sent. & exit /b 0)
if "%~1"=="" (echo Usage: run_frame_probe.bat address & exit /b 1)
set "ADDR=%~1"
if not exist "%LOGDIR%" mkdir "%LOGDIR%"
if exist "%LOG%" move /y "%LOG%" "%LOGDIR%\frame_probe_before.txt" >nul
set "STAGE=%TEMP%\fm_frame_probe_send"
if exist "%STAGE%" rmdir /s /q "%STAGE%"
mkdir "%STAGE%"
copy /y "%PROBE%" "%STAGE%\frame_probe" >nul || exit /b 1
copy /y "%HERE%run.sh" "%STAGE%\run.sh" >nul || exit /b 1

echo Copy to the Frame and run (type the headset's password when asked, then put the headset on)
"%SystemRoot%\System32\tar.exe" -cf - -C "%STAGE%" frame_probe run.sh | ssh steamos@%ADDR% "mkdir -p ~/fightingmania_frame_probe && tar -xf - -C ~/fightingmania_frame_probe && bash ~/fightingmania_frame_probe/run.sh" > "%LOG%"
rmdir /s /q "%STAGE%"
echo.
echo Log: %LOG%
echo Last lines:
powershell -NoProfile -Command "Get-Content -LiteralPath '%LOG%' | Select-String -Pattern 'SUMMARY|RESULT |attempts got' | ForEach-Object { $_.Line }"
endlocal
