@echo off
rem Fighting Mania VR (F5, F7): send the VR (OpenXR) Linux arm64 build to the Steam Frame, run it in VR, bring the logs back.
rem   port\frame\run_frame_vr.bat address [seconds] [mode]     address of the headset; seconds = how long the game runs (default 300);
rem       mode = words joined with +:  plain   without the mobile speed settings (LAMPS_LITE DYNRES BAKE CARPET_TEX)
rem                                    finish  glFinish before each eye image is released (FM573_XR_FINISH=1)   [F7 test]
rem                                    rl      right eye drawn and released first (FM573_XR_EYE_ORDER=rl)       [F7 test]
rem                                    t1      blind test (does what rl does; the name is not shown during the run, only in the report)
rem                                    relflush  glFlush right after each eye image is released (FM573_XR_RELFLUSH=1)   [F15 test]
rem                                    t2      blind test (does what relflush does; name hidden during the run)
rem                                    fence   same as no mode now (F17: the fence wait before the last eye's release is on by default)
rem                                    t3      blind test (same as fence; name hidden during the run)
rem                                    nofence the fence wait off (FM573_XR_FENCE=0): the old behaviour, flickers   [test]
rem                                    nofdm   Valve's foveation layer off (VK_LOADER_LAYERS_DISABLE='*fdm*')    [test]
rem                                    own     keep the player's saved scene settings (otherwise run A's are pinned: den, CRT 1, glow 1 ...)
rem                                    examples:  finish   rl   finish+rl   finish+nofdm   plain+rl      no mode = the default (fence on)
rem   port\frame\run_frame_vr.bat --dry-run [seconds] [mode]   only checks the files and the tools; contacts nothing
rem Needs: tar and ssh (Windows 10). TWO password prompts per run: (1) sends the files and starts the game on the headset, detached;
rem (2) waits for the game to end and brings back the logs. The game keeps running if this window is closed or Ctrl+C is pressed; to stop it
rem early leave the app from Steam's menu in the headset (the logs still come back), or run:  ssh steamos@ADDRESS "bash ~/fightingmania/program/run_vr.sh --stop"
rem If the window was closed before the logs came back:  port\frame\fetch_frame_vr_logs.bat address   (one more prompt)
rem Needs once before: push_frame_flat_data.bat (the two big game files) and push_frame_vr_assets.bat (the VR models and art).
rem Writes on the headset only inside ~/fightingmania: program\ is replaced, data\ gets the small files, user\ (saves, logs) is never touched
rem (the pinned scene settings go to a per-run copy, user_run\).
setlocal EnableDelayedExpansion
rem started from PowerShell 7, Windows PowerShell inherits its module path and loses Get-FileHash; empty = the default path
set "PSModulePath="
set "HERE=%~dp0"
set "REPO=F:\FightingMania\repo"
set "WORKDIR=F:\FightingMania\work\frame"
set "PROG=%WORKDIR%\out\FightingManiaVR_vr"
set "LOGDIR=%WORKDIR%\logs"
set "LOG=%LOGDIR%\frame_vr.txt"
set "DRY="
set "ADDR="
set "SECS=300"
set "PLAIN="
set "N=0"
for %%A in (%*) do (
  set "A=%%~A"
  if /i "!A!"=="--dry-run" (set "DRY=1") else (
    set "ISNUM="
    for /f "delims=0123456789" %%X in ("!A!") do set "ISNUM=no"
    if not defined ISNUM (set "SECS=!A!") else (
      rem a mode: only the words plain finish rl own, joined with +
      set "T=!A:+= !"
      set "ISMODE=1"
      for %%T in (!T!) do (
        set "OKW="
        for %%W in (plain --plain finish rl own nofdm t1 t2 t3 abtest relflush fence nofence) do if /i "%%T"=="%%W" set "OKW=1"
        if not defined OKW set "ISMODE="
      )
      if defined ISMODE (set "PLAIN=!A!") else (set "ADDR=!A!")
    )
  )
)
set /a CHK=%SECS% 2>nul
if "%CHK%"=="0" (echo seconds must be a number above 0. & exit /b 1)

where ssh >nul 2>&1 || (echo ssh was not found. & exit /b 1)
where tar >nul 2>&1 || (echo tar was not found. & exit /b 1)
set "MISSING="
for %%F in ("%PROG%" "%HERE%run_vr.sh" "%REPO%\game\game.toml" "%REPO%\game\GQ918_EAA_main.exe" "%REPO%\psxrecomp\bios\700b01.22g" "%REPO%\psxrecomp\bios\700B01.toml" "%REPO%\data573\main_flash.bin" "%REPO%\data573\card1.bin" "%REPO%\data573\cart_eeprom.bin" "%REPO%\data573\cart_id.bin" "%REPO%\data573\h8_response.bin" "%REPO%\data573\m48t58.bin") do (
  if not exist "%%~F" (echo MISSING: %%~F & set "MISSING=1")
)
if defined MISSING (echo Build the program first with build_vr.sh in WSL; the game files come from your own setup. & exit /b 1)
if defined DRY (
  echo Dry run: ssh, tar, the program, run_vr.sh and all game files found. Run time would be %SECS% s. Mode: %PLAIN%^(empty = default, fence on: speed settings on, run A's scene pinned^). Nothing was sent.
  for %%F in ("%PROG%") do echo Program: %%~fF, %%~zF bytes
  powershell -NoProfile -Command "(Get-FileHash -Algorithm MD5 -LiteralPath '%PROG%').Hash.ToLower() + '  program md5'"
  exit /b 0
)
if "%ADDR%"=="" (echo Usage: run_frame_vr.bat address [seconds] [plain|finish|rl|t1|t2|t3|abtest|relflush|fence|nofence|nofdm|own|a+b] & exit /b 1)
if not exist "%LOGDIR%" mkdir "%LOGDIR%"
if exist "%LOG%" move /y "%LOG%" "%LOGDIR%\frame_vr_before.txt" >nul
set "STAGE=%TEMP%\fm_frame_vr_send"
if exist "%STAGE%" rmdir /s /q "%STAGE%"
mkdir "%STAGE%\program" "%STAGE%\data\game" "%STAGE%\data\psxrecomp\bios" || exit /b 1
copy /y "%PROG%" "%STAGE%\program\FightingManiaVR_vr" >nul || exit /b 1
copy /y "%HERE%run_vr.sh" "%STAGE%\program\run_vr.sh" >nul || exit /b 1
copy /y "%REPO%\game\game.toml" "%STAGE%\data\game\game.toml" >nul || exit /b 1
copy /y "%REPO%\game\GQ918_EAA_main.exe" "%STAGE%\data\game\GQ918_EAA_main.exe" >nul || exit /b 1
copy /y "%REPO%\psxrecomp\bios\700B01.toml" "%STAGE%\data\psxrecomp\bios\700B01.toml" >nul || exit /b 1
copy /y "%REPO%\psxrecomp\bios\700b01.22g" "%STAGE%\data\700b01.22g" >nul || exit /b 1
for %%N in (cart_eeprom cart_id h8_response m48t58) do copy /y "%REPO%\data573\%%N.bin" "%STAGE%\data\%%N.bin" >nul || exit /b 1
rem the checksum list the headset checks the data against (the two big files are hashed here, not copied)
powershell -NoProfile -ExecutionPolicy Bypass -File "%HERE%make_flat_manifest.ps1" -Repo "%REPO%" -Out "%STAGE%\data\data.md5" || exit /b 1

echo Step 1 of 2: copy to the Frame and start the game (type the headset's password when asked)
"%SystemRoot%\System32\tar.exe" -cf - -C "%STAGE%" program data | ssh steamos@%ADDR% "mkdir -p ~/fightingmania && tar -xf - -C ~/fightingmania && bash ~/fightingmania/program/run_vr.sh --detach %SECS% %PLAIN%" > "%LOG%" 2>&1
set "SENDERR=%ERRORLEVEL%"
rmdir /s /q "%STAGE%"
type "%LOG%"
if not "%SENDERR%"=="0" (echo The copy or the start failed ^(exit %SENDERR%^). & exit /b 1)
echo.
echo The game runs for %SECS% s on the headset: put the headset on now.
rem The password for step 2 must not be asked while the player wears the headset: the headset's ssh server drops a login
rem that waits about 2 minutes for its password, so the fetch failed. Wait here first, then ask.
echo Step 2 of 2 starts when the run is over (%SECS% s). If you leave the app early from Steam's menu, press a key here.
timeout /t %SECS% 2>nul || ping -n %SECS% 127.0.0.1 >nul
echo.
echo Step 2 of 2: take the headset off and type the password to bring the logs back.
call "%HERE%fetch_frame_vr_logs.bat" %ADDR% %SECS%
endlocal
