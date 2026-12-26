@echo off
setlocal
rem Builds the Kronenfall editor target with the installed UE 5.8 engine.
set "ROOT=%~dp0.."
for %%I in ("%ROOT%") do set "ROOT=%%~fI"
set "UE_ROOT=E:\UE_5.8"

call "%UE_ROOT%\Engine\Build\BatchFiles\Build.bat" KronenfallEditor Win64 Development "-Project=%ROOT%\Kronenfall.uproject" -WaitMutex -NoHotReload -FromMsBuild
exit /b %ERRORLEVEL%
