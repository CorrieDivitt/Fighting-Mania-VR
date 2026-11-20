@echo off
rem Fighting Mania in MAME with the two in-memory sound patches.
rem MAME debugger window opens alongside the game; the patches need it.
if "%MAME_DIR%"=="" set "MAME_DIR=F:\FightingMania\tools\mame"
cd /d "%MAME_DIR%"
mame.exe fghtmn -window -debug -debugscript "%~dp0debugscripts\sound_fix_test2.txt" %*
