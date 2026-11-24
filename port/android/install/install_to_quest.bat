@echo off
rem Fighting Mania VR: install on a Meta Quest. See install_to_quest.ps1 for the options.
rem Example: install_to_quest.bat -Mame "D:\MAME\roms"
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0install_to_quest.ps1" %*
pause
