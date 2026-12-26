@echo off
setlocal
rem Recreates the empty gameplay map /Game/Maps/DerHof (arena is spawned at runtime).
set "ROOT=%~dp0.."
for %%I in ("%ROOT%") do set "ROOT=%%~fI"
set "UE_ROOT=E:\UE_5.8"

"%UE_ROOT%\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "%ROOT%\Kronenfall.uproject" -run=pythonscript -script="%ROOT%\Tools\create_map.py" -unattended -nullrhi -nosplash
exit /b %ERRORLEVEL%
