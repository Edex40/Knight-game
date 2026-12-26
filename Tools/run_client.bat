@echo off
setlocal
rem Starts a windowed client. Optional first argument: server IP (default 127.0.0.1).
set "ROOT=%~dp0.."
for %%I in ("%ROOT%") do set "ROOT=%%~fI"
set "UE_ROOT=E:\UE_5.8"
set "SERVER=%~1"
if "%SERVER%"=="" set "SERVER=127.0.0.1"

"%UE_ROOT%\Engine\Binaries\Win64\UnrealEditor.exe" "%ROOT%\Kronenfall.uproject" %SERVER% -game -windowed -ResX=1280 -ResY=720 -nosplash -log
