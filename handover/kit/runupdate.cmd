@echo off
set MSM2_WS_NO_PAUSE=1
call "%~dp0..\..\..\Update-WS.cmd" > "%~dp0update.log" 2>&1
echo exit=%ERRORLEVEL% >> "%~dp0update.log"
