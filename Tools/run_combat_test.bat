@echo off
setlocal
rem Runs the headless combat smoke test (-KFCombatTest) and reports PASS/FAIL.
set "ROOT=%~dp0.."
for %%I in ("%ROOT%") do set "ROOT=%%~fI"
set "UE_ROOT=E:\UE_5.8"
set "LOGFILE=%ROOT%\Saved\combat_test.log"
if not exist "%ROOT%\Saved" mkdir "%ROOT%\Saved"

"%UE_ROOT%\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "%ROOT%\Kronenfall.uproject" /Game/Maps/DerHof -server -nullrhi -unattended -nosplash -KFCombatTest -abslog="%LOGFILE%"

findstr /C:"KF_TEST_RESULT PASS" "%LOGFILE%" >nul
if errorlevel 1 (
    echo.
    echo KF combat test FAILED. Details:
    findstr /C:"KF_TEST_RESULT" /C:"KF_TEST FAIL" "%LOGFILE%"
    exit /b 1
)
echo.
findstr /C:"KF_TEST_RESULT" "%LOGFILE%"
exit /b 0
