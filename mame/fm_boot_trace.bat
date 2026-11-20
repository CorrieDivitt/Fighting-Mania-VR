@echo off
rem Fighting Mania: log the 700B01 BIOS boot path to error.log
if "%MAME_DIR%"=="" set MAME_DIR=F:\FightingMania\tools\mame
cd /d "%MAME_DIR%"
mame.exe fghtmn -window -debug -log -debugscript "%~dp0debugscripts\boot_trace.txt" %*
