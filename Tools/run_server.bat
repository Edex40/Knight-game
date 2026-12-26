@echo off
setlocal
rem Starts a headless dedicated server on UDP port 7777 (editor binary, no window).
set "ROOT=%~dp0.."
for %%I in ("%ROOT%") do set "ROOT=%%~fI"
set "UE_ROOT=E:\UE_5.8"

title Kronenfall Server (Port 7777)
"%UE_ROOT%\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "%ROOT%\Kronenfall.uproject" /Game/Maps/DerHof -server -nullrhi -unattended -nosplash -log -port=7777
