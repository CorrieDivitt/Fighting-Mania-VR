@echo off
rem Fighting Mania VR F7: wait for the run on the headset to end, then bring its logs back (report, console, play log, SteamVR CSV).
rem   port\frame\fetch_frame_vr_logs.bat address [seconds]   seconds = the run time you gave (default 300); waits at most that +120 s
rem One password prompt. Used by run_frame_vr.bat; run it by hand if that window was closed. Needs ssh and tar (Windows 10).
rem The logs go to work\frame\logs\run_<stamp>\ ; report.txt is also copied to work\frame\logs\frame_vr.txt.
setlocal EnableDelayedExpansion
set "PSModulePath="
set "ADDR=%~1"
set "SECS=%~2"
if "%SECS%"=="" set "SECS=300"
if "%ADDR%"=="" (echo Usage: fetch_frame_vr_logs.bat address [seconds] & exit /b 1)
set "LOGDIR=F:\FightingMania\work\frame\logs"
set "LOG=%LOGDIR%\frame_vr.txt"
if not exist "%LOGDIR%" mkdir "%LOGDIR%"
set "TGZ=%LOGDIR%\fetch_vr.tgz"
if exist "%TGZ%" del /q "%TGZ%"
ssh steamos@%ADDR% "bash ~/fightingmania/program/run_vr.sh --collect %SECS%" > "%TGZ%"
if errorlevel 1 (echo Fetching the logs failed. Run this again: fetch_frame_vr_logs.bat %ADDR% & exit /b 1)
set "EX=%LOGDIR%\_fetch_tmp"
if exist "%EX%" rmdir /s /q "%EX%"
mkdir "%EX%"
"%SystemRoot%\System32\tar.exe" -xzf "%TGZ%" -C "%EX%" || (echo Could not unpack %TGZ% & exit /b 1)
set "RUN="
for /d %%D in ("%EX%\run_*") do set "RUN=%%~nxD"
if not defined RUN (echo Nothing came back. & exit /b 1)
if exist "%LOGDIR%\!RUN!" rmdir /s /q "%LOGDIR%\!RUN!"
move "%EX%\!RUN!" "%LOGDIR%\!RUN!" >nul
rmdir /s /q "%EX%"
del /q "%TGZ%"
copy /y "%LOGDIR%\!RUN!\report.txt" "%LOG%" >nul
echo.
echo Logs: %LOGDIR%\!RUN!   (report.txt, console_vr.txt, play_*.txt, steamvr_perf.csv)
echo Report also at: %LOG%
echo Key lines:
powershell -NoProfile -Command "$l = Get-Content -LiteralPath '%LOG%'; $blind = [bool]($l | Select-String -Pattern 'test switches: mode [a-z0-9+]*\bt[1234]\b'); $r = $l | Select-String -Pattern 'RESULT|STOPPED|test switches|GL GPU pipeline ready|OpenXR (binding|session|interaction|Touch|Frame|Linux)|start-up stopped|RATE|PERF xr|XR eye time|XR fence wait|sample at|PROGRAM OUTPUT END'; if ($blind) { $r = $r | Where-Object { $_.Line -notmatch 'test switches|XR eye time|XR fence wait|eye.order|\bt[1234]\b' } }; $r | Select-Object -First 60 | ForEach-Object { $_.Line }"
endlocal
